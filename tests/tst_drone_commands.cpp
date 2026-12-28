// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fake_drone.h"

#include <QLocale>

using namespace groundseen;

class TestDroneCommands : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale::English); }
    void nothingIsSentBeforeTheConsent();
    void takeOffHasThreeSteps();
    void fliesToAPlace();
    void stopAndReturnChangeTheMode();
    void groundedDroneDoesNotFly();
    void refusalIsShown();
    void silenceIsShown();
    void otherVehiclesAreNotSupported();
    void consentEndsWithTheConnection();
    void missingDataIsRequested();
    void cameraIsAimed();
    void cameraDoesNotInterruptTheTakeOff();
    void routeStartsWithTheMotors();
    void routeGoesOnInTheAir();
};

void TestDroneCommands::nothingIsSentBeforeTheConsent()
{
    Station station;
    QVERIFY(station.hearDrone());
    QVERIFY(!station.commands.isEnabled());
    station.commands.takeOff(10);
    station.commands.stop();
    station.commands.returnHome();
    QTest::qWait(1'300); // longer than the pause between heartbeats
    QCOMPARE(station.drone.stationHeartbeats, 0);
    QVERIFY(station.drone.commands.isEmpty());

    station.commands.enable();
    QTRY_VERIFY(station.drone.stationHeartbeats > 0);
}

void TestDroneCommands::takeOffHasThreeSteps()
{
    Station station;
    QVERIFY(station.enable());
    station.drone.commands.clear();
    QVERIFY(station.commands.canTakeOff());
    station.commands.takeOff(12);
    QVERIFY(station.commands.statusText().contains("waiting"));
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Take off: accepted"));
    station.drone.commands.removeAll(MAV_CMD_SET_MESSAGE_INTERVAL);
    QCOMPARE(station.drone.commands,
             (QList<int>{MAV_CMD_DO_SET_MODE, MAV_CMD_COMPONENT_ARM_DISARM, MAV_CMD_NAV_TAKEOFF}));
    QCOMPARE(station.drone.takeOffHeightM, 12.0);
    QCOMPARE(station.drone.modes, (QList<double>{COPTER_MODE_GUIDED}));
}

void TestDroneCommands::fliesToAPlace()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    QVERIFY(station.enable());
    QVERIFY(station.commands.canFly());
    QCOMPARE(station.commands.heightM(), 30);
    station.commands.flyTo(QGeoCoordinate(-35.36, 149.17), 40);
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Fly to the place: accepted"));
    QCOMPARE(station.drone.lastPlace.x, -353600000);
    QCOMPARE(station.drone.lastPlace.y, 1491700000);
    QCOMPARE(station.drone.lastPlace.z, 40.0F);
    // In the air there is nothing to take off.
    QVERIFY(!station.commands.canTakeOff());
}

void TestDroneCommands::stopAndReturnChangeTheMode()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    QVERIFY(station.enable());
    station.commands.stop();
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Stop: accepted"));
    station.commands.returnHome();
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Return: accepted"));
    QCOMPARE(station.drone.modes, (QList<double>{COPTER_MODE_BRAKE, COPTER_MODE_RTL}));
}

void TestDroneCommands::groundedDroneDoesNotFly()
{
    Station station;
    QVERIFY(station.enable());
    QVERIFY(!station.commands.canFly());
    QVERIFY(!station.commands.canStop());
    station.commands.flyTo(QGeoCoordinate(-35.36, 149.17), 40);
    station.commands.takeOff(qQNaN());
    station.commands.takeOff(-5);
    QTest::qWait(300);
    station.drone.commands.removeAll(MAV_CMD_SET_MESSAGE_INTERVAL);
    QVERIFY(station.drone.commands.isEmpty());
}

void TestDroneCommands::refusalIsShown()
{
    Station station;
    QVERIFY(station.enable());
    station.drone.answer = MAV_RESULT_FAILED;
    station.commands.takeOff(12);
    QTRY_VERIFY(station.commands.hasFailed());
    QVERIFY(station.commands.statusText().startsWith("Take off: refused"));
    // Without the first step the motors must not start.
    QVERIFY(!station.drone.commands.contains(MAV_CMD_COMPONENT_ARM_DISARM));
    station.commands.clearStatus();
    QVERIFY(!station.commands.hasFailed());
    QCOMPARE(station.commands.statusText(), QString());
}

void TestDroneCommands::silenceIsShown()
{
    Station station;
    station.drone.armed = true;
    QVERIFY(station.enable());
    station.drone.answer.reset();
    station.commands.returnHome();
    QTRY_COMPARE_WITH_TIMEOUT(station.commands.statusText(), QStringLiteral("Return: no answer from the drone"), 8'000);
    QCOMPARE(station.drone.modes.size(), 3);
    QCOMPARE(station.drone.highestConfirmation, 2);
}

void TestDroneCommands::otherVehiclesAreNotSupported()
{
    Station station;
    station.drone.type = MAV_TYPE_FIXED_WING;
    QTRY_VERIFY(station.flight.isLoaded());
    QTest::qWait(200);
    QVERIFY(!station.commands.isSupported());
    station.commands.enable();
    QVERIFY(!station.commands.isEnabled());
}

void TestDroneCommands::consentEndsWithTheConnection()
{
    Station station;
    QVERIFY(station.enable());
    station.link.stop();
    QTRY_VERIFY(!station.link.isActive());
    QVERIFY(!station.commands.isEnabled());
    station.link.start();
    QVERIFY(station.hearDrone());
    QVERIFY(!station.commands.isEnabled());
    station.drone.stationHeartbeats = 0;
    QTest::qWait(1'200);
    QCOMPARE(station.drone.stationHeartbeats, 0);
}

void TestDroneCommands::missingDataIsRequested()
{
    Station station;
    station.drone.sendsPosition = false;
    QVERIFY(station.enable());
    QTRY_VERIFY(station.drone.commands.count(MAV_CMD_SET_MESSAGE_INTERVAL) >= 4);
}

void TestDroneCommands::cameraIsAimed()
{
    Station station;
    QVERIFY(station.enable());
    QVERIFY(!station.commands.canAim());
    station.commands.aimCamera(-45, 0);

    station.drone.hasGimbal = true;
    QTRY_VERIFY(station.commands.canAim());
    QCOMPARE(station.commands.cameraYawDeg(), 90);
    QCOMPARE(station.drone.commands.count(MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW), 0);
    station.commands.aimCamera(-60, 0);
    QTRY_COMPARE(station.drone.cameraPitchDeg, -60.0);
    station.commands.watchPlace(QGeoCoordinate(-35.36, 149.17));
    QTRY_COMPARE(int(station.drone.lastPlace.command), int(MAV_CMD_DO_SET_ROI_LOCATION));
    QCOMPARE(station.drone.lastPlace.x, -353600000);
    QCOMPARE(station.drone.lastPlace.z, 0.0F);
    QCOMPARE(station.commands.statusText(), QString());
}

void TestDroneCommands::cameraDoesNotInterruptTheTakeOff()
{
    Station station;
    station.drone.hasGimbal = true;
    QVERIFY(station.enable());
    QTRY_VERIFY(station.commands.canAim());
    station.commands.takeOff(12);
    station.commands.aimCamera(-90, 0);
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Take off: accepted"));
    QCOMPARE(station.drone.commands.count(MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW), 1);

    station.drone.answer = MAV_RESULT_UNSUPPORTED;
    station.commands.aimCamera(0, 0);
    QTRY_VERIFY(station.commands.hasFailed());
    QVERIFY(station.commands.statusText().endsWith("Camera: refused, the autopilot does not know this command"));
}

void TestDroneCommands::routeStartsWithTheMotors()
{
    Station station;
    QVERIFY(station.enable());
    station.commands.startRoute();
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Start the route: accepted"));
    station.drone.commands.removeAll(MAV_CMD_SET_MESSAGE_INTERVAL);
    QCOMPARE(station.drone.commands,
             (QList<int>{MAV_CMD_DO_SET_MODE, MAV_CMD_COMPONENT_ARM_DISARM, MAV_CMD_MISSION_START}));
}

void TestDroneCommands::routeGoesOnInTheAir()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    station.drone.mode = COPTER_MODE_BRAKE;
    QVERIFY(station.enable());
    QVERIFY(!station.commands.isFlyingRoute());
    station.commands.startRoute();
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Start the route: accepted"));
    station.drone.commands.removeAll(MAV_CMD_SET_MESSAGE_INTERVAL);
    QCOMPARE(station.drone.commands, QList<int>{MAV_CMD_MISSION_START});
    station.drone.mode = COPTER_MODE_AUTO;
    QTRY_VERIFY(station.commands.isFlyingRoute());
}

QTEST_GUILESS_MAIN(TestDroneCommands)
#include "tst_drone_commands.moc"
