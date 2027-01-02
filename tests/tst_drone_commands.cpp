// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fake_drone.h"

#include <QLocale>
#include <QSignalSpy>

using namespace groundseen;

class TestDroneCommands : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale::English); }
    void nothingIsSentBeforeTheConsent();
    void saysThatThePositionIsMissing();
    void takeOffHasThreeSteps();
    void fliesToAPlace();
    void stopAndReturnChangeTheMode();
    void groundedDroneDoesNotFly();
    void refusalIsShown();
    void silenceIsShown();
    void otherVehiclesAreNotSupported();
    void consentEndsWithTheConnection();
    void missingDataIsRequested();
    void restartedDroneIsAskedAgain();
    void cameraIsAimed();
    void cameraZooms();
    void zoomThatIsNotReportedIsNoticed();
    void cameraDoesNotInterruptTheTakeOff();
    void routeStartsWithTheMotors();
    void routeGoesOnInTheAir();
    void sticksMoveTheDrone();
    void smallMovesOfTheStickAreIgnored();
    void sticksNeedTheirMode();
    void anotherCommandEndsSteering();
    void anotherModeEndsSteering();
    void sticksRespectTheLimitsOfHeight();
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

void TestDroneCommands::saysThatThePositionIsMissing()
{
    Station station;
    station.drone.sendsPosition = false;
    QVERIFY(station.hearDrone());
    QVERIFY(!station.commands.isPositionMissing());
    QTRY_VERIFY_WITH_TIMEOUT(station.commands.isPositionMissing(), 6'000);
    station.drone.sendsPosition = true;
    QTRY_VERIFY(!station.commands.isPositionMissing());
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

    // The reason is on the screen too, and what to do about it.
    station.drone.complaint = "Arm: Need Position Estimate";
    station.commands.takeOff(12);
    QTRY_VERIFY(station.commands.statusText().contains("\nNeed Position Estimate\n"));
    QVERIFY(station.commands.statusText().startsWith("Take off: refused\n"));
    QVERIFY(station.commands.statusText().contains("try again"));
}

void TestDroneCommands::silenceIsShown()
{
    Station station;
    station.drone.armed = true;
    QVERIFY(station.enable());
    station.drone.answer.reset();
    station.commands.returnHome();
    QVERIFY(station.commands.isWaiting());
    QTRY_COMPARE_WITH_TIMEOUT(station.commands.statusText(), QStringLiteral("Return: no answer from the drone"), 8'000);
    QVERIFY(!station.commands.isWaiting());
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
    QVERIFY(station.hearDrone());
    station.commands.enable();
    QTRY_VERIFY(station.drone.commands.count(MAV_CMD_SET_MESSAGE_INTERVAL) >= 4);
    QVERIFY(!station.commands.canTakeOff()); // it may be in the air
}

void TestDroneCommands::restartedDroneIsAskedAgain()
{
    Station station;
    QVERIFY(station.enable());
    QSignalSpy restarted(&station.commands, &DroneCommands::restarted);
    station.drone.restart();
    QTRY_VERIFY(!station.commands.canTakeOff());
    // Nobody but us asks it to send its position.
    QTRY_VERIFY_WITH_TIMEOUT(station.commands.canTakeOff(), 6'000);
    QCOMPARE(restarted.count(), 1);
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

void TestDroneCommands::cameraZooms()
{
    Station station;
    station.drone.hasGimbal = true;
    station.drone.viewAngleDeg = 60;
    QVERIFY(station.enable());
    QTRY_COMPARE(station.commands.viewAngleDeg(), 60);
    station.commands.zoomCamera(1);
    QTRY_COMPARE(station.drone.zoomDirection, 1.0);
    station.commands.zoomCamera(0);
    QTRY_COMPARE(station.drone.zoomDirection, 0.0);
    QTRY_COMPARE(station.commands.viewAngleDeg(), 20);
    station.commands.zoomCamera(-1);
    QTRY_COMPARE(station.commands.viewAngleDeg(), 60);
    QTest::qWait(3'500); // longer than the camera may be silent
    QVERIFY(!station.commands.isZoomNotReported());
    QCOMPARE(station.commands.statusText(), QString());

    station.drone.answer = MAV_RESULT_UNSUPPORTED;
    station.commands.zoomCamera(1);
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Zoom: refused, this camera cannot do it"));
}

void TestDroneCommands::zoomThatIsNotReportedIsNoticed()
{
    Station station;
    station.drone.hasGimbal = true;
    station.drone.viewAngleDeg = 60;
    station.drone.reportsZoom = false;
    QVERIFY(station.enable());
    QTRY_COMPARE(station.commands.viewAngleDeg(), 60);
    QVERIFY(!station.commands.isZoomNotReported());
    station.commands.zoomCamera(1);
    station.commands.zoomCamera(0);
    QTRY_VERIFY(station.commands.isZoomNotReported());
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
    // On a busy computer the answer may be late, then the command is repeated.
    QVERIFY(station.drone.commands.contains(MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW));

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
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Fly the route: accepted"));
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
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Fly the route: accepted"));
    station.drone.commands.removeAll(MAV_CMD_SET_MESSAGE_INTERVAL);
    QCOMPARE(station.drone.commands, QList<int>{MAV_CMD_MISSION_START});
    station.drone.mode = COPTER_MODE_AUTO;
    QTRY_VERIFY(station.commands.isFlyingRoute());
}

void TestDroneCommands::sticksMoveTheDrone()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    QVERIFY(station.enable());
    QVERIFY(station.commands.canSteer());
    QTest::qWait(300);
    QVERIFY(station.drone.speeds.isEmpty());

    station.commands.setSteeringSpeedMps(5);
    station.commands.steer(1, 0, -1, 1);
    QVERIFY(station.commands.isSteering());
    QTRY_VERIFY(station.drone.speeds.size() >= 5); // goes on without new moves of the stick
    const Speeds speeds = station.drone.speeds.last();
    QCOMPARE(speeds.forwardMps, 5.0);
    QCOMPARE(speeds.rightMps, 0.0);
    QCOMPARE(speeds.upMps, -2.0);
    QVERIFY(std::abs(speeds.turnDegPerS - 45) < 0.01);

    station.commands.steer(1, 1, 0, 0);
    QTRY_VERIFY(std::abs(std::hypot(station.drone.speeds.last().forwardMps,
                                    station.drone.speeds.last().rightMps) - 5) < 0.3);

    station.commands.release();
    QVERIFY(!station.commands.isSteering());
    QTRY_VERIFY(station.drone.speeds.size() >= 3 && station.drone.speeds.last() == Speeds{});
    QTest::qWait(800);
    const auto count = station.drone.speeds.size();
    QTest::qWait(300);
    QCOMPARE(station.drone.speeds.size(), count); // after a few stops the station is silent
}

void TestDroneCommands::smallMovesOfTheStickAreIgnored()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    QVERIFY(station.enable());
    station.commands.steer(0.05, qQNaN(), -0.05, 0.05);
    QTRY_VERIFY(station.drone.speeds.size() >= 2);
    QCOMPARE(station.drone.speeds.last(), Speeds{});
}

void TestDroneCommands::sticksNeedTheirMode()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    station.drone.mode = COPTER_MODE_AUTO;
    station.drone.obeysModes = true;
    QVERIFY(station.enable());
    QVERIFY(!station.commands.canSteer());
    station.commands.steer(1, 0, 0, 0);
    QVERIFY(!station.commands.isSteering());
    QTest::qWait(300);
    QVERIFY(station.drone.speeds.isEmpty());

    station.commands.takeControl();
    QTRY_COMPARE(station.commands.statusText(), QStringLiteral("Manual control: accepted"));
    QTRY_VERIFY(station.commands.canSteer());
    QCOMPARE(station.drone.modes, QList<double>{COPTER_MODE_GUIDED});
}

void TestDroneCommands::anotherCommandEndsSteering()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    QVERIFY(station.enable());
    station.commands.steer(1, 0, 0, 0);
    QTRY_VERIFY(!station.drone.speeds.isEmpty());
    station.commands.flyTo(QGeoCoordinate(-35.36, 149.17), 40);
    QVERIFY(!station.commands.isSteering());
    QTRY_VERIFY(station.drone.commands.contains(MAV_CMD_DO_REPOSITION));
    // Not even a stop: it would cancel the flight to the place.
    const auto count = station.drone.speeds.size();
    QTest::qWait(500);
    QCOMPARE(station.drone.speeds.size(), count);
}

void TestDroneCommands::anotherModeEndsSteering()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 30;
    QVERIFY(station.enable());
    station.commands.steer(1, 0, 0, 0);
    QTRY_VERIFY(!station.drone.speeds.isEmpty());
    station.drone.mode = COPTER_MODE_LOITER; // the pilot took the remote control
    QTRY_VERIFY(!station.commands.isSteering());
    station.drone.mode = COPTER_MODE_GUIDED;
    QTRY_VERIFY(station.commands.canSteer());
    QVERIFY(!station.commands.isSteering());
}

void TestDroneCommands::sticksRespectTheLimitsOfHeight()
{
    Station station;
    station.drone.armed = true;
    station.drone.heightM = 2.5;
    QVERIFY(station.enable());
    station.commands.steer(0, 0, -1, 0);
    QTRY_VERIFY(station.drone.speeds.size() >= 2);
    QCOMPARE(station.drone.speeds.last().upMps, 0.0);
    station.commands.steer(0, 0, 1, 0);
    QTRY_COMPARE(station.drone.speeds.last().upMps, 2.0);

    station.drone.heightM = station.flight.altitudeLimitM() + 1;
    QTRY_COMPARE(station.drone.speeds.last().upMps, 0.0);
    station.commands.steer(0, 0, -1, 0);
    QTRY_COMPARE(station.drone.speeds.last().upMps, -2.0);
}

QTEST_GUILESS_MAIN(TestDroneCommands)
#include "tst_drone_commands.moc"
