// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/plan_items.h"
#include "mavlink/plan_transfer.h"
#include "mavlink/station.h"

#include <QTest>

#include <functional>

using namespace groundseen;

namespace {

constexpr std::int64_t kSecondUs = 1'000'000;
constexpr std::uint8_t kDrone = 7;

const Route kRoute{.points = {{{44.8, 20.4}, 30}, {{44.801, 20.4}, 40}, {{44.801, 20.402}, 50.5}}, .speedMps = 6};

template <typename Data, typename Encode>
mavlink_message_t fromDrone(Data data, Encode encode)
{
    data.target_system = kStationSystemId;
    mavlink_message_t message{};
    encode(kDrone, MAV_COMP_ID_AUTOPILOT1, &message, &data);
    return message;
}

mavlink_message_t requestFor(int seq, MAV_MISSION_TYPE type = MAV_MISSION_TYPE_MISSION)
{
    mavlink_mission_request_int_t request{};
    request.seq = std::uint16_t(seq);
    request.mission_type = std::uint8_t(type);
    return fromDrone(request, mavlink_msg_mission_request_int_encode);
}

mavlink_message_t ackOf(int result, MAV_MISSION_TYPE type = MAV_MISSION_TYPE_MISSION)
{
    mavlink_mission_ack_t ack{};
    ack.type = std::uint8_t(result);
    ack.mission_type = std::uint8_t(type);
    return fromDrone(ack, mavlink_msg_mission_ack_encode);
}

// The storage of an autopilot. It takes a list and gives it back.
class Autopilot
{
public:
    std::vector<mavlink_mission_item_int_t> stored;

    std::vector<mavlink_message_t> answer(const mavlink_message_t &message)
    {
        switch (message.msgid) {
        case MAVLINK_MSG_ID_MISSION_COUNT: {
            m_expected = mavlink_msg_mission_count_get_count(&message);
            stored.clear();
            return {m_expected == 0 ? ackOf(MAV_MISSION_ACCEPTED) : requestFor(0)};
        }
        case MAVLINK_MSG_ID_MISSION_ITEM_INT: {
            mavlink_mission_item_int_t item;
            mavlink_msg_mission_item_int_decode(&message, &item);
            if (item.seq == stored.size())
                stored.push_back(item);
            return {stored.size() == m_expected ? ackOf(MAV_MISSION_ACCEPTED) : requestFor(int(stored.size()))};
        }
        case MAVLINK_MSG_ID_MISSION_REQUEST_LIST: {
            mavlink_mission_count_t count{};
            count.count = std::uint16_t(stored.size());
            return {fromDrone(count, mavlink_msg_mission_count_encode)};
        }
        case MAVLINK_MSG_ID_MISSION_REQUEST_INT:
            return {fromDrone(stored.at(mavlink_msg_mission_request_int_get_seq(&message)),
                              mavlink_msg_mission_item_int_encode)};
        case MAVLINK_MSG_ID_MISSION_ACK:
            ++ackCount;
            return {};
        default:
            return {};
        }
    }

    int ackCount = 0;

private:
    std::size_t m_expected = 0;
};

// Runs an exchange to its end. The function says which of the packets get lost.
void run(PlanTransfer &transfer, Autopilot &autopilot, const std::function<bool(int)> &isLost = [](int) { return false; })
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
    Autopilot autopilot;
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
    Autopilot autopilot;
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
    Autopilot autopilot;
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
    Autopilot autopilot;
    autopilot.stored = itemsOf(kRoute);
    PlanTransfer transfer;
    transfer.startSending(MAV_MISSION_TYPE_MISSION, {});
    run(transfer, autopilot);
    QCOMPARE(transfer.state(), PlanState::Done);
    QVERIFY(autopilot.stored.empty());
}

QTEST_APPLESS_MAIN(TestPlanTransfer)
#include "tst_plan_transfer.moc"
