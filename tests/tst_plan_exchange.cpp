// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/plan_exchange.h"

#include "fake_drone.h"
#include "mavlink/plan_items.h"

#include <QDir>
#include <QLocale>
#include <QStandardPaths>

using namespace groundseen;

namespace {

const QList<QGeoCoordinate> kPath{{-35.363, 149.165}, {-35.362, 149.165}, {-35.362, 149.166}};
const QList<QGeoCoordinate> kFence{{-35.37, 149.16}, {-35.35, 149.16}, {-35.35, 149.17}, {-35.37, 149.17}};

struct Exchange : Station {
    FlightPlan plan;
    PlanExchange exchange;

    Exchange()
    {
        plan.clearRoute();
        plan.setFence({});
        exchange.setPlan(&plan);
        exchange.setCommands(&commands);
    }
};

} // namespace

class TestPlanExchange : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void nothingIsSentBeforeTheConsent();
    void routeIsStoredInTheDrone();
    void linkMayComeLater();
    void changedRouteHasToBeSentAgain();
    void routeIsReadFromTheDrone();
    void unknownCommandsAreReported();
    void droneWithoutARoute();
    void fenceIsStoredAndTurnedOn();
    void emptyFenceIsRemoved();
    void refusalIsShown();
    void routeInTheAirIsNotReplaced();
    void connectionEndsTheExchange();
    void restartedDroneNeedsTheRouteAgain();
};

void TestPlanExchange::initTestCase()
{
    QLocale::setDefault(QLocale::English);
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestPlanExchange-") + QDir(QCoreApplication::applicationDirPath()).dirName());
}

void TestPlanExchange::cleanupTestCase()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestPlanExchange::restartedDroneNeedsTheRouteAgain()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QTRY_VERIFY(station.exchange.isRouteInDrone());
    station.drone.restart();
    QTRY_VERIFY_WITH_TIMEOUT(!station.exchange.isRouteInDrone(), 6'000);
    QCOMPARE(station.exchange.statusText(), QString());
}

void TestPlanExchange::nothingIsSentBeforeTheConsent()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    QVERIFY(station.hearDrone());
    station.exchange.sendRoute();
    station.exchange.readRoute();
    station.exchange.sendFence();
    QVERIFY(!station.exchange.isBusy());
    QCOMPARE(station.exchange.statusText(), QString());
}

void TestPlanExchange::routeIsStoredInTheDrone()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    station.plan.setHeightM(45);
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QVERIFY(station.exchange.isBusy());
    QTRY_COMPARE(station.exchange.statusText(), QStringLiteral("The route is stored in the drone."));
    QVERIFY(!station.exchange.hasFailed());
    QVERIFY(station.exchange.isRouteInDrone());
    QCOMPARE(routeOf(station.drone.route.stored).route, station.plan.plannedRoute());
    QVERIFY(station.drone.fence.stored.empty());
}

void TestPlanExchange::linkMayComeLater()
{
    // QML sets the properties of objects in any order.
    Exchange station;
    station.commands.setLink(nullptr);
    station.commands.setLink(&station.link);
    station.plan.setRoutePath(kPath);
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QTRY_VERIFY(station.exchange.isRouteInDrone());
}

void TestPlanExchange::changedRouteHasToBeSentAgain()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QTRY_VERIFY(station.exchange.isRouteInDrone());
    station.plan.setPointHeight(1, 60);
    QVERIFY(!station.exchange.isRouteInDrone());
}

void TestPlanExchange::routeIsReadFromTheDrone()
{
    Exchange station;
    const Route route{.points = {{{-35.36, 149.16}, 25}, {{-35.37, 149.17}, 35}}, .speedMps = 4, .returnsHome = false};
    station.drone.route.stored = itemsOf(route);
    for (std::size_t i = 0; i < station.drone.route.stored.size(); ++i)
        station.drone.route.stored[i].seq = std::uint16_t(i);
    QVERIFY(station.enable());
    station.exchange.readRoute();
    QTRY_COMPARE(station.exchange.statusText(), QStringLiteral("The route was read from the drone."));
    QCOMPARE(station.plan.plannedRoute(), route);
    QVERIFY(station.exchange.isRouteInDrone());
}

void TestPlanExchange::unknownCommandsAreReported()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QTRY_VERIFY(station.exchange.isRouteInDrone());
    station.drone.route.stored[3].command = MAV_CMD_NAV_LOITER_TIME;
    station.exchange.readRoute();
    QTRY_VERIFY(station.exchange.hasFailed());
    QCOMPARE(station.plan.route().size(), 2);
    // What the drone would fly is not what the user sees.
    QVERIFY(!station.exchange.isRouteInDrone());
}

void TestPlanExchange::droneWithoutARoute()
{
    Exchange station;
    QVERIFY(station.enable());
    station.exchange.readRoute();
    QTRY_COMPARE(station.exchange.statusText(), QStringLiteral("The drone has no route."));
    QVERIFY(station.exchange.hasFailed());
    QVERIFY(!station.exchange.isRouteInDrone());
}

void TestPlanExchange::fenceIsStoredAndTurnedOn()
{
    Exchange station;
    station.plan.setFence(kFence);
    QVERIFY(station.enable());
    station.exchange.sendFence();
    QTRY_VERIFY(station.drone.fenceActive);
    QCOMPARE(station.drone.fence.stored.size(), 4U);
    QCOMPARE(station.exchange.statusText(), QStringLiteral("The fence is stored in the drone."));
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Fence: accepted"));
    QVERIFY(station.drone.route.stored.empty());
}

void TestPlanExchange::emptyFenceIsRemoved()
{
    Exchange station;
    station.drone.fence.stored.resize(4);
    station.drone.fenceActive = true;
    QVERIFY(station.enable());
    station.exchange.sendFence();
    QTRY_COMPARE(station.exchange.statusText(), QStringLiteral("The fence was removed from the drone."));
    QTRY_VERIFY(!station.drone.fenceActive);
    QVERIFY(station.drone.fence.stored.empty());
}

void TestPlanExchange::refusalIsShown()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    station.plan.setFence(kFence);
    station.drone.route.result = MAV_MISSION_NO_SPACE;
    station.drone.fence.result = MAV_MISSION_DENIED;
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QTRY_COMPARE(station.exchange.statusText(), QStringLiteral("Refused: the drone has no room for so many points."));
    QVERIFY(station.exchange.hasFailed());
    QVERIFY(!station.exchange.isRouteInDrone());
    station.exchange.sendFence();
    QTRY_VERIFY(station.exchange.statusText().startsWith("Refused by the drone"));
    // A fence that was not stored must not be turned on.
    QTest::qWait(300);
    QVERIFY(!station.drone.commands.contains(MAV_CMD_DO_FENCE_ENABLE));
}

void TestPlanExchange::routeInTheAirIsNotReplaced()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    station.drone.armed = true;
    station.drone.heightM = 30;
    station.drone.mode = COPTER_MODE_AUTO;
    QVERIFY(station.enable());
    QTRY_VERIFY(station.commands.isFlyingRoute());
    station.exchange.sendRoute();
    QVERIFY(!station.exchange.isBusy());
}

void TestPlanExchange::connectionEndsTheExchange()
{
    Exchange station;
    station.plan.setRoutePath(kPath);
    QVERIFY(station.enable());
    station.exchange.sendRoute();
    QTRY_VERIFY(station.exchange.isRouteInDrone());
    station.link.stop();
    QTRY_VERIFY(!station.link.isActive());
    QVERIFY(!station.exchange.isRouteInDrone());
    QCOMPARE(station.exchange.statusText(), QString());
}

QTEST_GUILESS_MAIN(TestPlanExchange)
#include "tst_plan_exchange.moc"
