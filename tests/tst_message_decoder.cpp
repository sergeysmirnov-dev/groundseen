// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/flight_mode.h"
#include "mavlink/message_decoder.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>

using namespace groundseen;

namespace {

constexpr std::int64_t kTimeUs = 1'778'581'800'000'000;
constexpr std::uint8_t kVehicleId = 1;

mavlink_message_t heartbeat(std::uint8_t systemId, std::uint8_t componentId)
{
    mavlink_message_t message{};
    mavlink_msg_heartbeat_pack(systemId, componentId, &message, MAV_TYPE_QUADROTOR,
                               MAV_AUTOPILOT_ARDUPILOTMEGA, MAV_MODE_FLAG_SAFETY_ARMED,
                               COPTER_MODE_RTL, MAV_STATE_ACTIVE);
    return message;
}

mavlink_message_t position(std::int32_t lat, std::int32_t lon)
{
    mavlink_message_t message{};
    mavlink_msg_global_position_int_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, 0, lat, lon,
                                         634'500, 50'500, 300, -400, -150, 0);
    return message;
}

mavlink_message_t attitude(float yawRad)
{
    mavlink_message_t message{};
    mavlink_msg_attitude_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, 0, 0.1f, -0.2f, yawRad,
                              0, 0, 0);
    return message;
}

mavlink_message_t battery(std::uint16_t voltageMv, std::int8_t remainingPercent)
{
    mavlink_message_t message{};
    mavlink_msg_sys_status_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, 0, 0, 0, 0, voltageMv,
                                0, remainingPercent, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    return message;
}

mavlink_message_t gps(std::uint8_t fixType, std::uint8_t satellites)
{
    mavlink_message_t message{};
    mavlink_msg_gps_raw_int_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, 0, fixType, 0, 0, 0,
                                 0, 0, 0, 0, satellites, 0, 1'250, 0, 0, 0, 0);
    return message;
}

// Angles are applied in the order used by MAVLink: yaw, pitch, roll.
mavlink_message_t gimbal(double rollDeg, double pitchDeg, double yawDeg, std::uint16_t flags,
                         std::uint8_t componentId = MAV_COMP_ID_GIMBAL, std::uint8_t gimbalId = 0)
{
    constexpr double halfRadian = std::numbers::pi / 360;
    const double cr = std::cos(rollDeg * halfRadian), sr = std::sin(rollDeg * halfRadian);
    const double cp = std::cos(pitchDeg * halfRadian), sp = std::sin(pitchDeg * halfRadian);
    const double cy = std::cos(yawDeg * halfRadian), sy = std::sin(yawDeg * halfRadian);
    const float quaternion[4] = {
        float(cr * cp * cy + sr * sp * sy), float(sr * cp * cy - cr * sp * sy),
        float(cr * sp * cy + sr * cp * sy), float(cr * cp * sy - sr * sp * cy)};
    mavlink_message_t message{};
    mavlink_msg_gimbal_device_attitude_status_pack(kVehicleId, componentId, &message, 0, 0, 0, flags,
                                                   quaternion, 0, 0, 0, 0, 0, 0, gimbalId);
    return message;
}

mavlink_message_t mount(float pitchDeg, float yawDeg, float yawFromNorthDeg)
{
    mavlink_message_t message{};
    mavlink_msg_mount_orientation_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, 0, 0, pitchDeg,
                                       yawDeg, yawFromNorthDeg);
    return message;
}

mavlink_message_t cameraFov(float horizontalDeg)
{
    const float quaternion[4] = {1, 0, 0, 0};
    mavlink_message_t message{};
    mavlink_msg_camera_fov_status_pack(kVehicleId, MAV_COMP_ID_CAMERA, &message, 0, 0, 0, 0, 0, 0, 0,
                                       quaternion, horizontalDeg, 40, 0, 0);
    return message;
}

mavlink_message_t photo(std::int32_t latitude, float heightM, std::uint8_t camera = 0,
                        std::uint8_t flags = CAMERA_FEEDBACK_PHOTO)
{
    mavlink_message_t message{};
    mavlink_msg_camera_feedback_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, 0, 0, camera, 1, latitude,
                                     latitude == 0 ? 0 : 200'000'000, 300, heightM, 0, 0, 0, 0, flags, 1);
    return message;
}

mavlink_message_t statusText(std::uint8_t severity, const char *text, std::uint16_t id = 0,
                             std::uint8_t part = 0)
{
    char field[MAVLINK_MSG_STATUSTEXT_FIELD_TEXT_LEN] = {};
    std::copy_n(text, std::min(std::strlen(text), sizeof(field)), field);
    mavlink_message_t message{};
    mavlink_msg_statustext_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, severity, field, id, part);
    return message;
}

} // namespace

class TestMessageDecoder : public QObject
{
    Q_OBJECT

private slots:
    void heartbeatGivesModeAndArmedState();
    void positionIsConvertedToPlainUnits();
    void zeroPositionIsNotAPlace();
    void headingIsBetween0And360_data();
    void headingIsBetween0And360();
    void brokenAttitudeIsIgnored();
    void unknownBatteryValuesStayEmpty();
    void gpsNeeds3dFix();
    void gimbalAnglesComeFromQuaternion_data();
    void gimbalAnglesComeFromQuaternion();
    void gimbalYawFrameFollowsFlags_data();
    void gimbalYawFrameFollowsFlags();
    void brokenGimbalAnglesAreIgnored();
    void mountPrefersYawFromNorth();
    void unknownCameraFovIsIgnored();
    void zoomIsRead();
    void photoKeepsItsPlace();
    void otherCameraReportsAreNotPhotos();
    void textKeepsItsLevel();
    void longTextIsJoined();
    void everyAutopilotPacketIsCounted();
    void otherDevicesAreIgnored();
    void modeNameDependsOnVehicleType();
};

void TestMessageDecoder::heartbeatGivesModeAndArmedState()
{
    FlightStore store;
    decodeMessage(kTimeUs, heartbeat(kVehicleId, MAV_COMP_ID_AUTOPILOT1), store);
    const auto &samples = store.vehicle(kVehicleId).heartbeats.samples();
    QCOMPARE(samples.size(), 1u);
    QCOMPARE(samples[0].timestampUs, kTimeUs);
    QCOMPARE(samples[0].modeName, std::string("RTL"));
    QVERIFY(samples[0].armed);
}

void TestMessageDecoder::positionIsConvertedToPlainUnits()
{
    FlightStore store;
    decodeMessage(kTimeUs, position(-353'633'000, 1'491'652'000), store);
    const VehicleData &vehicle = store.vehicle(kVehicleId);
    QCOMPARE(vehicle.positions.samples().at(0).latitudeDeg, -35.3633);
    QCOMPARE(vehicle.positions.samples().at(0).longitudeDeg, 149.1652);
    const MotionSample motion = vehicle.motion.samples().at(0);
    QCOMPARE(motion.altitudeAboveHomeM, 50.5);
    QCOMPARE(motion.altitudeAboveSeaM, 634.5);
    QCOMPARE(motion.groundSpeedMps, 5.0);
    QCOMPARE(motion.climbMps, 1.5);
}

void TestMessageDecoder::zeroPositionIsNotAPlace()
{
    FlightStore store;
    decodeMessage(kTimeUs, position(0, 0), store);
    QVERIFY(store.vehicle(kVehicleId).positions.samples().empty());
    QCOMPARE(store.vehicle(kVehicleId).motion.samples().size(), 1u);
}

void TestMessageDecoder::headingIsBetween0And360_data()
{
    constexpr float pi = std::numbers::pi_v<float>;
    QTest::addColumn<float>("yawRad");
    QTest::addColumn<double>("expectedDeg");
    QTest::newRow("north") << 0.0f << 0.0;
    QTest::newRow("east") << pi / 2 << 90.0;
    QTest::newRow("west") << -pi / 2 << 270.0;
    QTest::newRow("just below north") << -1e-20f << 0.0;
}

void TestMessageDecoder::headingIsBetween0And360()
{
    QFETCH(float, yawRad);
    QFETCH(double, expectedDeg);
    FlightStore store;
    decodeMessage(kTimeUs, attitude(yawRad), store);
    const double headingDeg = store.vehicle(kVehicleId).attitudes.samples().at(0).headingDeg;
    QVERIFY(headingDeg >= 0 && headingDeg < 360);
    QVERIFY(std::abs(headingDeg - expectedDeg) < 1e-4);
}

void TestMessageDecoder::brokenAttitudeIsIgnored()
{
    FlightStore store;
    decodeMessage(kTimeUs, attitude(std::numeric_limits<float>::quiet_NaN()), store);
    QVERIFY(store.vehicle(kVehicleId).attitudes.samples().empty());
}

void TestMessageDecoder::unknownBatteryValuesStayEmpty()
{
    FlightStore store;
    decodeMessage(kTimeUs, battery(12'600, 87), store);
    decodeMessage(kTimeUs + 1, battery(std::numeric_limits<std::uint16_t>::max(), -1), store);
    const auto &samples = store.vehicle(kVehicleId).batteries.samples();
    QCOMPARE(samples.at(0).remainingPercent.value(), 87);
    QCOMPARE(samples.at(0).voltageV.value(), 12.6);
    QVERIFY(!samples.at(1).remainingPercent);
    QVERIFY(!samples.at(1).voltageV);
}

void TestMessageDecoder::gpsNeeds3dFix()
{
    FlightStore store;
    decodeMessage(kTimeUs, gps(GPS_FIX_TYPE_3D_FIX, 14), store);
    decodeMessage(kTimeUs + 1, gps(GPS_FIX_TYPE_2D_FIX, 255), store);
    const auto &samples = store.vehicle(kVehicleId).gps.samples();
    QVERIFY(samples.at(0).hasFix);
    QCOMPARE(samples.at(0).satelliteCount.value(), 14);
    QVERIFY(!samples.at(1).hasFix);
    QVERIFY(!samples.at(1).satelliteCount);
    QCOMPARE(samples.at(0).horizontalErrorM.value(), 1.25);
}

void TestMessageDecoder::gimbalAnglesComeFromQuaternion_data()
{
    QTest::addColumn<double>("rollDeg");
    QTest::addColumn<double>("pitchDeg");
    QTest::addColumn<double>("yawDeg");
    QTest::newRow("forward") << 0.0 << 0.0 << 0.0;
    QTest::newRow("tilted and turned") << 5.0 << -40.0 << 120.0;
    QTest::newRow("almost down") << -3.0 << -80.0 << -60.0;
    QTest::newRow("straight down") << 0.0 << -90.0 << 30.0;
}

void TestMessageDecoder::gimbalAnglesComeFromQuaternion()
{
    QFETCH(double, rollDeg);
    QFETCH(double, pitchDeg);
    QFETCH(double, yawDeg);
    FlightStore store;
    decodeMessage(kTimeUs, gimbal(rollDeg, pitchDeg, yawDeg, 0), store);
    const CameraAngleSample angle = store.vehicle(kVehicleId).cameraAngles.samples().at(0);
    // Near the vertical a float quaternion keeps only a few hundredths of a degree.
    QVERIFY(std::abs(angle.rollDeg - rollDeg) < 0.01);
    QVERIFY(std::abs(angle.pitchDeg - pitchDeg) < 0.05);
    QVERIFY(std::abs(angle.yawDeg - yawDeg) < 0.01);
}

void TestMessageDecoder::gimbalYawFrameFollowsFlags_data()
{
    QTest::addColumn<int>("flags");
    QTest::addColumn<bool>("fromNorth");
    QTest::newRow("no flags") << 0 << false;
    QTest::newRow("yaw lock of an older device") << int(GIMBAL_DEVICE_FLAGS_YAW_LOCK) << true;
    QTest::newRow("north") << int(GIMBAL_DEVICE_FLAGS_YAW_IN_EARTH_FRAME) << true;
    QTest::newRow("vehicle frame wins over yaw lock")
        << int(GIMBAL_DEVICE_FLAGS_YAW_LOCK | GIMBAL_DEVICE_FLAGS_YAW_IN_VEHICLE_FRAME) << false;
}

void TestMessageDecoder::gimbalYawFrameFollowsFlags()
{
    QFETCH(int, flags);
    QFETCH(bool, fromNorth);
    FlightStore store;
    decodeMessage(kTimeUs, gimbal(0, -45, 10, std::uint16_t(flags)), store);
    QCOMPARE(store.vehicle(kVehicleId).cameraAngles.samples().at(0).yawFromNorth, fromNorth);
}

void TestMessageDecoder::brokenGimbalAnglesAreIgnored()
{
    FlightStore store;
    mavlink_message_t message{};
    const float zero[4] = {};
    const float broken[4] = {std::numeric_limits<float>::quiet_NaN(), 0, 0, 0};
    for (const float *quaternion : {zero, broken}) {
        mavlink_msg_gimbal_device_attitude_status_pack(kVehicleId, MAV_COMP_ID_GIMBAL, &message, 0, 0,
                                                       0, 0, quaternion, 0, 0, 0, 0, 0, 0, 0);
        decodeMessage(kTimeUs, message, store);
    }
    decodeMessage(kTimeUs, gimbal(0, -45, 0, 0, MAV_COMP_ID_AUTOPILOT1, 2), store); // second gimbal
    QVERIFY(store.vehicle(kVehicleId).cameraAngles.samples().empty());
}

void TestMessageDecoder::mountPrefersYawFromNorth()
{
    constexpr float unknown = std::numeric_limits<float>::quiet_NaN();
    FlightStore store;
    decodeMessage(kTimeUs, mount(-60, 10, 200), store);
    decodeMessage(kTimeUs + 1, mount(-60, 10, unknown), store);
    decodeMessage(kTimeUs + 2, mount(unknown, 10, 200), store);
    const auto &samples = store.vehicle(kVehicleId).cameraAngles.samples();
    QCOMPARE(samples.size(), 2u);
    QVERIFY(samples[0].yawFromNorth);
    QCOMPARE(samples[0].yawDeg, 200.0);
    QCOMPARE(samples[0].pitchDeg, -60.0);
    QVERIFY(!samples[1].yawFromNorth);
    QCOMPARE(samples[1].yawDeg, 10.0);
}

void TestMessageDecoder::unknownCameraFovIsIgnored()
{
    FlightStore store;
    decodeMessage(kTimeUs, cameraFov(62.5f), store);
    decodeMessage(kTimeUs + 1, cameraFov(std::numeric_limits<float>::quiet_NaN()), store);
    decodeMessage(kTimeUs + 2, cameraFov(0), store);
    const auto &samples = store.vehicle(kVehicleId).cameraFovs.samples();
    QCOMPARE(samples.size(), 1u);
    QCOMPARE(samples[0].horizontalDeg, 62.5);
}

void TestMessageDecoder::zoomIsRead()
{
    FlightStore store;
    mavlink_message_t message{};
    for (const float percent : {40.0F, std::numeric_limits<float>::quiet_NaN()}) {
        mavlink_msg_camera_settings_pack(kVehicleId, MAV_COMP_ID_CAMERA, &message, 0, CAMERA_MODE_VIDEO, percent, 0,
                                         0);
        decodeMessage(kTimeUs, message, store);
    }
    const auto answer = [&](std::uint16_t command, std::uint8_t result) {
        mavlink_msg_command_ack_pack(kVehicleId, MAV_COMP_ID_AUTOPILOT1, &message, command, result, 0, 0, 255, 0);
        decodeMessage(kTimeUs + 1, message, store);
    };
    answer(MAV_CMD_SET_CAMERA_ZOOM, MAV_RESULT_UNSUPPORTED);
    answer(MAV_CMD_NAV_TAKEOFF, MAV_RESULT_ACCEPTED);
    answer(MAV_CMD_SET_CAMERA_ZOOM, MAV_RESULT_ACCEPTED);
    const auto &samples = store.vehicle(kVehicleId).cameraZooms.samples();
    QCOMPARE(samples.size(), 2u);
    QCOMPARE(samples[0].percent, 40.0);
    QVERIFY(std::isnan(samples[1].percent));
}

void TestMessageDecoder::photoKeepsItsPlace()
{
    FlightStore store;
    decodeMessage(kTimeUs, photo(450'000'000, 62.5f), store);
    const auto &samples = store.vehicle(kVehicleId).photos.samples();
    QCOMPARE(samples.size(), 1u);
    QCOMPARE(samples[0].timestampUs, kTimeUs);
    QCOMPARE(samples[0].latitudeDeg, 45.0);
    QCOMPARE(samples[0].longitudeDeg, 20.0);
    QCOMPARE(samples[0].altitudeAboveHomeM, 62.5);
}

void TestMessageDecoder::otherCameraReportsAreNotPhotos()
{
    FlightStore store;
    decodeMessage(kTimeUs, photo(450'000'000, 60, 1), store); // the second camera
    decodeMessage(kTimeUs, photo(450'000'000, 60, 0, CAMERA_FEEDBACK_VIDEO), store);
    decodeMessage(kTimeUs, photo(0, 60), store); // the place is unknown
    decodeMessage(kTimeUs, photo(450'000'000, std::numeric_limits<float>::quiet_NaN()), store);
    QVERIFY(store.vehicle(kVehicleId).photos.samples().empty());
}

void TestMessageDecoder::textKeepsItsLevel()
{
    FlightStore store;
    decodeMessage(kTimeUs, statusText(MAV_SEVERITY_CRITICAL, "EKF variance"), store);
    decodeMessage(kTimeUs + 1, statusText(MAV_SEVERITY_WARNING, "Battery 1 is low"), store);
    decodeMessage(kTimeUs + 2, statusText(MAV_SEVERITY_INFO, "Reached waypoint"), store);
    const auto &samples = store.vehicle(kVehicleId).messages.samples();
    QCOMPARE(samples.size(), 3u);
    QCOMPARE(samples[0].text, std::string("EKF variance"));
    QVERIFY(samples[0].level == MessageLevel::Error);
    QVERIFY(samples[1].level == MessageLevel::Warning);
    QVERIFY(samples[2].level == MessageLevel::Info);
}

void TestMessageDecoder::longTextIsJoined()
{
    const std::string firstPart(50, 'a');
    FlightStore store;
    decodeMessage(kTimeUs, statusText(MAV_SEVERITY_ERROR, firstPart.c_str(), 7, 0), store);
    decodeMessage(kTimeUs + 1, statusText(MAV_SEVERITY_ERROR, "end", 7, 1), store);
    decodeMessage(kTimeUs + 2, statusText(MAV_SEVERITY_ERROR, "next", 8, 0), store);
    const auto &samples = store.vehicle(kVehicleId).messages.samples();
    QCOMPARE(samples.size(), 2u);
    QCOMPARE(samples[0].text, firstPart + "end");
    QCOMPARE(samples[1].text, std::string("next"));
}

void TestMessageDecoder::everyAutopilotPacketIsCounted()
{
    FlightStore store;
    mavlink_message_t message = heartbeat(kVehicleId, MAV_COMP_ID_AUTOPILOT1);
    message.msgid = 0xEEEEEE; // a type we do not know
    message.seq = 77;
    decodeMessage(kTimeUs, message, store);
    const auto &packets = store.vehicle(kVehicleId).packets.samples();
    QCOMPARE(packets.size(), 1u);
    QCOMPARE(int(packets[0].sequence), 77);
}

void TestMessageDecoder::otherDevicesAreIgnored()
{
    FlightStore store;
    decodeMessage(kTimeUs, heartbeat(255, MAV_COMP_ID_MISSIONPLANNER), store);
    decodeMessage(kTimeUs, heartbeat(kVehicleId, MAV_COMP_ID_CAMERA), store);
    QVERIFY(store.vehicles().empty());
}

void TestMessageDecoder::modeNameDependsOnVehicleType()
{
    constexpr std::uint8_t ardupilot = MAV_AUTOPILOT_ARDUPILOTMEGA;
    QCOMPARE(flightModeName(ardupilot, MAV_TYPE_HEXAROTOR, 5), std::string("LOITER"));
    QCOMPARE(flightModeName(ardupilot, MAV_TYPE_FIXED_WING, 5), std::string("FBWA"));
    QCOMPARE(flightModeName(ardupilot, MAV_TYPE_QUADROTOR, 99), std::string("Mode 99"));
    QCOMPARE(flightModeName(MAV_AUTOPILOT_PX4, MAV_TYPE_QUADROTOR, 5), std::string("Mode 5"));
}

QTEST_GUILESS_MAIN(TestMessageDecoder)
#include "tst_message_decoder.moc"
