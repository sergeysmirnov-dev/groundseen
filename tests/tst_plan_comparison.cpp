// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "plan_storage.h"

#include "core/geo.h"
#include "models/plan_comparison.h"

#include <QDir>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

namespace {

using namespace groundseen;

const QString kFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");
constexpr std::uint8_t kFlightSystemId = 1;

// Metres east and north of the takeoff point in the recording.
GeoPoint at(double eastM, double northM)
{
    return LocalFrame({-35.3633, 149.1652}).toGeo({eastM, northM});
}

// Two of the lines that the drone really flew.
const Route kFlownRoute{.points = {{at(-210, -100), 50}, {at(210, -100), 50}, {at(210, -60), 50}, {at(-210, -60), 50}}};

QByteArray recordOf(const mavlink_message_t &message, std::int64_t timestampUs)
{
    QByteArray record(8 + MAVLINK_MAX_PACKET_LEN, Qt::Uninitialized);
    qToBigEndian<quint64>(quint64(timestampUs), record.data());
    const auto size = mavlink_msg_to_send_buffer(reinterpret_cast<std::uint8_t *>(record.data() + 8), &message);
    record.truncate(8 + size);
    return record;
}

// The same flight, but the station has first sent a route.
QByteArray flightWithRoute(const Route &route)
{
    QFile file(kFlight);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray flight = file.readAll();
    const auto startUs = std::int64_t(qFromBigEndian<quint64>(flight.constData()));
    const auto items = itemsOf(route);
    mavlink_mission_count_t count{};
    count.count = std::uint16_t(items.size());
    QByteArray log = recordOf(packPlanMessage(count, kFlightSystemId), startUs);
    for (std::size_t i = 0; i < items.size(); ++i) {
        mavlink_mission_item_int_t item = items[i];
        item.seq = std::uint16_t(i);
        log += recordOf(packPlanMessage(item, kFlightSystemId), startUs);
    }
    mavlink_mission_ack_t ack{};
    ack.target_system = kStationSystemId;
    mavlink_message_t message{};
    mavlink_msg_mission_ack_encode(kFlightSystemId, MAV_COMP_ID_AUTOPILOT1, &message, &ack);
    return log + recordOf(message, startUs) + flight;
}

} // namespace

class TestPlanComparison : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void flightIsCompared();
    void nothingToCompareWithoutARoute();
    void nothingIsDoneWhileHidden();
    void recordedRouteIsTaken();

private:
    static bool open(FlightReplay &replay, const QString &path)
    {
        QSignalSpy spy(&replay, &FlightReplay::flightChanged);
        replay.open(QUrl::fromLocalFile(path));
        return spy.wait() && replay.isLoaded();
    }
};

void TestPlanComparison::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestPlanComparison-") + QDir(QCoreApplication::applicationDirPath()).dirName());
    cleanup();
}

void TestPlanComparison::cleanup()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestPlanComparison::flightIsCompared()
{
    FlightReplay replay;
    FlightPlan plan;
    PlanComparison comparison;
    comparison.setPlan(&plan);
    comparison.setFlight(&replay);
    QVERIFY(open(replay, kFlight));
    Route route = kFlownRoute;
    route.points.push_back({at(500, 500), 50});
    plan.setPlannedRoute(route);
    // The drone landed at home, outside of this area.
    plan.setFence({{-35.3650, 149.1600}, {-35.3650, 149.1700}, {-35.3634, 149.1700}, {-35.3634, 149.1600}});

    QTRY_COMPARE(comparison.points().size(), 5);
    QCOMPARE(comparison.reachedCount(), 4);
    QVERIFY(std::abs(comparison.points()[1].timeS - 263) < 1);
    QVERIFY(std::abs(comparison.points()[1].heightM - 50) < 0.5);
    QVERIFY(!comparison.points()[4].reached);
    QVERIFY(comparison.farthestM() < 5);
    QVERIFY(comparison.farthestS() > 100);
    QVERIFY(!comparison.fenceExits().isEmpty());
    QVERIFY(!comparison.canTakeRoute());
}

void TestPlanComparison::nothingToCompareWithoutARoute()
{
    FlightReplay replay;
    FlightPlan plan;
    PlanComparison comparison;
    comparison.setPlan(&plan);
    comparison.setFlight(&replay);
    QSignalSpy spy(&comparison, &PlanComparison::resultChanged);
    QVERIFY(open(replay, kFlight));
    QTRY_VERIFY(!spy.isEmpty());
    QVERIFY(comparison.points().isEmpty());
    QVERIFY(comparison.fenceExits().isEmpty());
    QVERIFY(qIsNaN(comparison.farthestM()));
}

void TestPlanComparison::nothingIsDoneWhileHidden()
{
    FlightReplay replay;
    FlightPlan plan;
    PlanComparison comparison;
    comparison.setActive(false);
    comparison.setPlan(&plan);
    comparison.setFlight(&replay);
    QVERIFY(open(replay, kFlight));
    plan.setPlannedRoute(kFlownRoute);
    QTest::qWait(50);
    QVERIFY(comparison.points().isEmpty());
    comparison.setActive(true);
    QTRY_COMPARE(comparison.points().size(), 4);
}

void TestPlanComparison::recordedRouteIsTaken()
{
    QTemporaryDir folder;
    QFile file(folder.filePath(QStringLiteral("flight.tlog")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(flightWithRoute(kFlownRoute));
    file.close();

    FlightReplay replay;
    FlightPlan plan;
    plan.setRoutePath({{-35.36, 149.16}, {-35.361, 149.16}});
    PlanComparison comparison;
    comparison.setPlan(&plan);
    comparison.setFlight(&replay);
    QVERIFY(open(replay, file.fileName()));
    QTRY_VERIFY(comparison.canTakeRoute());

    comparison.takeRoute();
    QTRY_VERIFY(!comparison.canTakeRoute());
    QCOMPARE(plan.route().size(), 4);
    QCOMPARE(comparison.reachedCount(), 4);
    QCOMPARE(plan.lines().size(), 1); // the old route is not lost
}

QTEST_GUILESS_MAIN(TestPlanComparison)
#include "tst_plan_comparison.moc"
