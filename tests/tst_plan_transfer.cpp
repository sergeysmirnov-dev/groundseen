// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "plan_storage.h"

#include "mavlink/plan_items.h"
#include "mavlink/recorded_routes.h"

#include <QTest>

#include <functional>

using namespace groundseen;

namespace {

constexpr std::int64_t kSecondUs = 1'000'000;
const Route kRoute{.points = {{{44.8, 20.4}, 30}, {{44.801, 20.4}, 40}, {{44.801, 20.402}, 50.5}}, .speedMps = 6};

// Runs an exchange to its end. The function says which of the packets get lost.
void run(PlanTransfer &transfer, PlanStorage &autopilot, const std::function<bool(int)> &isLost = [](int) { return false; })
{
    int packet = 0;
    for (std::int64_t timeUs = 0; timeUs < 300 * kSecondUs; timeUs += kSecondUs / 10) {
        while (const auto message = transfer.takeDue(timeUs)) {
            if (isLost(packet++))
                continue;
            for (const mavlink_message_t &answer : autopilot.answer(packPlanMessage(*message, kDrone))) {
                if (!isLost(packet++))
                    transfer.onMessage(answer);
            }
        }
        if (transfer.state() != PlanState::Running)
            return;
    }
}

// Runs an exchange as a recording sees it, up to the given number of packets.
void runRecorded(PlanTransfer &transfer, PlanStorage &autopilot, RecordedRoutes &routes, int packetLimit = 1000)
{
    int packet = 0;
    for (std::int64_t timeUs = 0; timeUs < 10 * kSecondUs; timeUs += kSecondUs / 10) {
        while (const auto message = transfer.takeDue(timeUs)) {
            const mavlink_message_t sent = packPlanMessage(*message, kDrone);
            if (packet++ < packetLimit)
                routes.read(sent);
            for (const mavlink_message_t &answer : autopilot.answer(sent)) {
                if (packet++ < packetLimit)
                    routes.read(answer);
                transfer.onMessage(answer);
            }
        }
    }
}

} // namespace

class TestPlanTransfer : public QObject
{
    Q_OBJECT

private slots:
    void routeStartsWithTakeoff();
    void routeSurvivesTheConversion();
    void unknownItemsAreCounted();
    void fenceCornersKnowTheirNumber();
    void routeIsStoredAndReadBack();
    void lostPacketsAreRepeated();
    void silenceIsReported();
    void rejectionIsReported();
    void earlyAckIsIgnored();
    void otherExchangesAreIgnored();
    void emptyListClears();
    void sentRouteIsFoundInTheRecording();
    void readRouteIsFoundInTheRecording();
    void unfinishedRouteIsNotFound();
    void refusedRouteIsNotFound();
};

void TestPlanTransfer::routeStartsWithTakeoff()
{
    const auto items = itemsOf(kRoute);
    QCOMPARE(items.size(), 7U); // home, takeoff, speed, three points, return
    QCOMPARE(int(items[1].command), int(MAV_CMD_NAV_TAKEOFF));
    QCOMPARE(items[1].z, 30.0f);
    QCOMPARE(items[3].x, 448'000'000);
    QCOMPARE(items[3].y, 204'000'000);
    QCOMPARE(int(items.back().command), int(MAV_CMD_NAV_RETURN_TO_LAUNCH));
    QVERIFY(itemsOf({}).empty());
}

void TestPlanTransfer::routeSurvivesTheConversion()
{
    const ReadRoute read = routeOf(itemsOf(kRoute));
    QCOMPARE(read.skippedCount, 0);
    QCOMPARE(read.route.speedMps, 6.0);
    QVERIFY(read.route.returnsHome);
    QCOMPARE(read.route.points.size(), 3U);
    QCOMPARE(read.route.points[2].place.latitudeDeg, 44.801);
    QCOMPARE(read.route.points[2].place.longitudeDeg, 20.402);
    QCOMPARE(read.route.points[2].heightM, 50.5);
}

void TestPlanTransfer::unknownItemsAreCounted()
{
    auto items = itemsOf(kRoute);
    items[3].frame = MAV_FRAME_GLOBAL; // height above the sea
    items[4].param1 = 10;              // the point is still shown
    items[6].command = MAV_CMD_DO_DIGICAM_CONTROL;
    const ReadRoute read = routeOf(items);
    QCOMPARE(read.skippedCount, 3);
    QCOMPARE(read.route.points.size(), 2U);
    QVERIFY(!read.route.returnsHome);
}

void TestPlanTransfer::fenceCornersKnowTheirNumber()
{
    const std::vector<GeoPoint> corners{{44.8, 20.4}, {44.81, 20.4}, {44.81, 20.41}, {44.8, 20.41}};
    const auto items = fenceItemsOf(corners);
    QCOMPARE(items.size(), 4U);
    for (const auto &item : items) {
        QCOMPARE(int(item.command), int(MAV_CMD_NAV_FENCE_POLYGON_VERTEX_INCLUSION));
        QCOMPARE(int(item.mission_type), int(MAV_MISSION_TYPE_FENCE));
        QCOMPARE(item.param1, 4.0f);
    }
    QCOMPARE(items[2].x, 448'100'000);
}

void TestPlanTransfer::routeIsStoredAndReadBack()
{
    PlanStorage autopilot;
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    run(transfer, autopilot);
    QCOMPARE(transfer.state(), PlanState::Done);
    QCOMPARE(transfer.doneCount(), 7);
    QCOMPARE(autopilot.stored.size(), 7U);

    transfer.startReading(MAV_MISSION_TYPE_MISSION);
    run(transfer, autopilot);
    QCOMPARE(transfer.state(), PlanState::Done);
    QCOMPARE(routeOf(transfer.items()).route.points.size(), 3U);
    // The autopilot has to know that its list has arrived.
    QCOMPARE(autopilot.ackCount, 1);
}

void TestPlanTransfer::lostPacketsAreRepeated()
{
    PlanStorage autopilot;
    PlanTransfer transfer;
    const auto everyThird = [](int packet) { return packet % 3 == 1; };
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    run(transfer, autopilot, everyThird);
    QCOMPARE(transfer.state(), PlanState::Done);
    QCOMPARE(autopilot.stored.size(), 7U);

    transfer.startReading(MAV_MISSION_TYPE_MISSION);
    run(transfer, autopilot, everyThird);
    QCOMPARE(transfer.state(), PlanState::Done);
    QCOMPARE(transfer.items().size(), 7U);
    for (int i = 0; i < 7; ++i)
        QCOMPARE(int(transfer.items()[std::size_t(i)].seq), i);
}

void TestPlanTransfer::silenceIsReported()
{
    PlanStorage autopilot;
    PlanTransfer transfer;
    int packets = 0;
    transfer.startReading(MAV_MISSION_TYPE_MISSION);
    run(transfer, autopilot, [&packets](int) { return ++packets > 0; });
    QCOMPARE(transfer.state(), PlanState::NoAnswer);
    QCOMPARE(packets, 6);
}

void TestPlanTransfer::rejectionIsReported()
{
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    QVERIFY(transfer.takeDue(0).has_value());
    transfer.onMessage(ackOf(MAV_MISSION_NO_SPACE));
    QCOMPARE(transfer.state(), PlanState::Rejected);
    QCOMPARE(transfer.result(), int(MAV_MISSION_NO_SPACE));
    QVERIFY(!transfer.takeDue(10 * kSecondUs).has_value());
}

void TestPlanTransfer::earlyAckIsIgnored()
{
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    transfer.onMessage(requestFor(0));
    transfer.onMessage(ackOf(MAV_MISSION_ACCEPTED));
    QCOMPARE(transfer.state(), PlanState::Running);
}

void TestPlanTransfer::otherExchangesAreIgnored()
{
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    transfer.onMessage(requestFor(0, MAV_MISSION_TYPE_FENCE));
    transfer.onMessage(ackOf(MAV_MISSION_ERROR, MAV_MISSION_TYPE_FENCE));
    mavlink_mission_request_int_t request{};
    request.target_system = 254; // another ground station
    mavlink_message_t message{};
    mavlink_msg_mission_request_int_encode(kDrone, MAV_COMP_ID_AUTOPILOT1, &message, &request);
    transfer.onMessage(message);
    QCOMPARE(transfer.state(), PlanState::Running);
    QCOMPARE(transfer.doneCount(), 0);
}

void TestPlanTransfer::emptyListClears()
{
    PlanStorage autopilot;
    autopilot.stored = itemsOf(kRoute);
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, {});
    run(transfer, autopilot);
    QCOMPARE(transfer.state(), PlanState::Done);
    QVERIFY(autopilot.stored.empty());
}

void TestPlanTransfer::sentRouteIsFoundInTheRecording()
{
    RecordedRoutes routes;
    QVERIFY(!routes.routeOf(kDrone));
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    PlanStorage autopilot;
    runRecorded(transfer, autopilot, routes);
    QCOMPARE(transfer.state(), PlanState::Done);
    QVERIFY(routes.routeOf(kDrone).has_value());
    QCOMPARE(routes.routeOf(kDrone)->route, kRoute);
    QVERIFY(!routes.routeOf(kDrone + 1));
}

void TestPlanTransfer::readRouteIsFoundInTheRecording()
{
    RecordedRoutes routes;
    PlanTransfer transfer;
    transfer.startReading(MAV_MISSION_TYPE_MISSION);
    PlanStorage autopilot;
    autopilot.stored = itemsOf(kRoute);
    for (std::size_t i = 0; i < autopilot.stored.size(); ++i)
        autopilot.stored[i].seq = std::uint16_t(i);
    runRecorded(transfer, autopilot, routes);
    QCOMPARE(transfer.state(), PlanState::Done);
    QVERIFY(routes.routeOf(kDrone).has_value());
    QCOMPARE(routes.routeOf(kDrone)->route, kRoute);
}

void TestPlanTransfer::unfinishedRouteIsNotFound()
{
    RecordedRoutes routes;
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    PlanStorage autopilot;
    runRecorded(transfer, autopilot, routes, 5);
    routes.read(ackOf(MAV_MISSION_ACCEPTED));
    QVERIFY(!routes.routeOf(kDrone));
}

void TestPlanTransfer::refusedRouteIsNotFound()
{
    RecordedRoutes routes;
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(kRoute));
    PlanStorage autopilot;
    autopilot.result = MAV_MISSION_DENIED;
    runRecorded(transfer, autopilot, routes);
    QVERIFY(!routes.routeOf(kDrone));
}

QTEST_APPLESS_MAIN(TestPlanTransfer)
#include "tst_plan_transfer.moc"
