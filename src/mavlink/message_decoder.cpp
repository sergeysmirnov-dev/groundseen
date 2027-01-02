// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/message_decoder.h"

#include "core/camera_angles.h"
#include "mavlink/flight_mode.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>

namespace groundseen {

namespace {

constexpr double kDegreesPerRadian = 180.0 / std::numbers::pi;

double headingDeg(double yawRad)
{
    const double degrees = std::fmod(yawRad * kDegreesPerRadian, 360.0);
    // Adding 360 to a tiny negative number gives exactly 360.
    const double heading = degrees < 0 ? degrees + 360.0 : degrees;
    return heading < 360.0 ? heading : 0.0;
}

void decodeHeartbeat(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_heartbeat_t data;
    mavlink_msg_heartbeat_decode(&message, &data);
    vehicle.kind =
        isArduPilotCopter(data.autopilot, data.type) ? VehicleKind::ArduPilotCopter : VehicleKind::Other;
    vehicle.heartbeats.append({
        .timestampUs = timestampUs,
        .modeName = flightModeName(data.autopilot, data.type, data.custom_mode),
        .armed = (data.base_mode & MAV_MODE_FLAG_SAFETY_ARMED) != 0,
    });
}

void decodePosition(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_global_position_int_t data;
    mavlink_msg_global_position_int_decode(&message, &data);
    vehicle.motion.append({
        .timestampUs = timestampUs,
        .altitudeAboveHomeM = data.relative_alt / 1000.0,
        .altitudeAboveSeaM = data.alt / 1000.0,
        .groundSpeedMps = std::hypot(data.vx, data.vy) / 100.0,
        .climbMps = -data.vz / 100.0,
    });
    // ArduPilot sends zeros until it knows where it is.
    if (data.lat != 0 || data.lon != 0) {
        vehicle.positions.append({
            .timestampUs = timestampUs,
            .latitudeDeg = data.lat / 1e7,
            .longitudeDeg = data.lon / 1e7,
        });
    }
}

void decodeAttitude(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_attitude_t data;
    mavlink_msg_attitude_decode(&message, &data);
    if (!std::isfinite(data.roll) || !std::isfinite(data.pitch) || !std::isfinite(data.yaw))
        return;
    vehicle.attitudes.append({
        .timestampUs = timestampUs,
        .rollDeg = data.roll * kDegreesPerRadian,
        .pitchDeg = data.pitch * kDegreesPerRadian,
        .headingDeg = headingDeg(data.yaw),
    });
}

void decodeBattery(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_sys_status_t data;
    mavlink_msg_sys_status_decode(&message, &data);
    BatterySample sample{.timestampUs = timestampUs};
    if (data.battery_remaining >= 0)
        sample.remainingPercent = data.battery_remaining;
    if (data.voltage_battery != std::numeric_limits<std::uint16_t>::max())
        sample.voltageV = data.voltage_battery / 1000.0;
    vehicle.batteries.append(sample);
}

void decodeGps(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_gps_raw_int_t data;
    mavlink_msg_gps_raw_int_decode(&message, &data);
    GpsSample sample{.timestampUs = timestampUs, .hasFix = data.fix_type >= GPS_FIX_TYPE_3D_FIX};
    if (data.satellites_visible != std::numeric_limits<std::uint8_t>::max())
        sample.satelliteCount = data.satellites_visible;
    if (data.h_acc != 0)
        sample.horizontalErrorM = data.h_acc / 1000.0;
    vehicle.gps.append(sample);
}

void decodeGimbal(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_gimbal_device_attitude_status_t data;
    mavlink_msg_gimbal_device_attitude_status_decode(&message, &data);
    // An autopilot numbers simple gimbals from 1. The flight has one camera for now.
    if (data.gimbal_device_id > 1)
        return;
    double w = data.q[0], x = data.q[1], y = data.q[2], z = data.q[3];
    const double length = std::sqrt(w * w + x * x + y * y + z * z);
    if (!std::isfinite(length) || length < 0.5)
        return;
    w /= length;
    x /= length;
    y /= length;
    z /= length;

    const double sinPitch = std::clamp(2 * (w * y - z * x), -1.0, 1.0);
    double rollRad = 0;
    double yawRad = 0;
    if (std::abs(sinPitch) > 0.9999) {
        // Straight down roll and yaw are the same rotation, so all of it goes to yaw.
        yawRad = std::atan2(2 * (w * z - x * y), 1 - 2 * (x * x + z * z));
    } else {
        rollRad = std::atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y));
        yawRad = std::atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z));
    }

    // Older devices set neither frame flag and report the frame through the yaw lock.
    constexpr int frameFlags =
        GIMBAL_DEVICE_FLAGS_YAW_IN_EARTH_FRAME | GIMBAL_DEVICE_FLAGS_YAW_IN_VEHICLE_FRAME;
    const int northFlag = (data.flags & frameFlags) != 0 ? GIMBAL_DEVICE_FLAGS_YAW_IN_EARTH_FRAME
                                                         : GIMBAL_DEVICE_FLAGS_YAW_LOCK;
    addCameraAngle(vehicle, {
        .timestampUs = timestampUs,
        .rollDeg = rollRad * kDegreesPerRadian,
        .pitchDeg = std::asin(sinPitch) * kDegreesPerRadian,
        .yawDeg = yawRad * kDegreesPerRadian,
        .yawFromNorth = (data.flags & northFlag) != 0,
    });
}

void decodeMount(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_mount_orientation_t data;
    mavlink_msg_mount_orientation_decode(&message, &data);
    const bool yawFromNorth = std::isfinite(data.yaw_absolute);
    const float yawDeg = yawFromNorth ? data.yaw_absolute : data.yaw;
    if (!std::isfinite(data.roll) || !std::isfinite(data.pitch) || !std::isfinite(yawDeg))
        return;
    addCameraAngle(vehicle, {
        .timestampUs = timestampUs,
        .rollDeg = data.roll,
        .pitchDeg = data.pitch,
        .yawDeg = yawDeg,
        .yawFromNorth = yawFromNorth,
    });
}

void decodeCameraFov(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_camera_fov_status_t data;
    mavlink_msg_camera_fov_status_decode(&message, &data);
    // Also false for NaN, which means that the angle is unknown.
    if (data.hfov > 0 && data.hfov < 180)
        vehicle.cameraFovs.append({.timestampUs = timestampUs, .horizontalDeg = data.hfov});
}

void decodeCameraSettings(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_camera_settings_t data;
    mavlink_msg_camera_settings_decode(&message, &data);
    if (data.zoomLevel >= 0 && data.zoomLevel <= 100)
        vehicle.cameraZooms.append({.timestampUs = timestampUs, .percent = data.zoomLevel});
}

void decodeZoomAnswer(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_command_ack_t data;
    mavlink_msg_command_ack_decode(&message, &data);
    if (data.command == MAV_CMD_SET_CAMERA_ZOOM && data.result == MAV_RESULT_ACCEPTED)
        vehicle.cameraZooms.append(
            {.timestampUs = timestampUs, .percent = std::numeric_limits<double>::quiet_NaN()});
}

void decodePhoto(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_camera_feedback_t data;
    mavlink_msg_camera_feedback_decode(&message, &data);
    // The flight has one camera for now, and the message may also report the start of a video.
    if (data.cam_idx != 0 || data.flags == CAMERA_FEEDBACK_VIDEO)
        return;
    if ((data.lat == 0 && data.lng == 0) || !std::isfinite(data.alt_rel))
        return;
    vehicle.photos.append({
        .timestampUs = timestampUs,
        .latitudeDeg = data.lat / 1e7,
        .longitudeDeg = data.lng / 1e7,
        .altitudeAboveHomeM = data.alt_rel,
    });
}

// A gimbal and a camera are often separate devices with their own component ids.
void decodeCameraMessage(std::int64_t timestampUs, const mavlink_message_t &message, FlightStore &store)
{
    const bool fromAutopilot = message.compid == MAV_COMP_ID_AUTOPILOT1;
    const bool fromGimbal = fromAutopilot || message.compid == MAV_COMP_ID_GIMBAL;
    const bool fromCamera = fromAutopilot || message.compid == MAV_COMP_ID_CAMERA;

    if (message.msgid == MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS && fromGimbal)
        decodeGimbal(timestampUs, message, store.vehicle(message.sysid));
    else if (message.msgid == MAVLINK_MSG_ID_MOUNT_ORIENTATION && fromGimbal)
        decodeMount(timestampUs, message, store.vehicle(message.sysid));
    else if (message.msgid == MAVLINK_MSG_ID_CAMERA_FOV_STATUS && fromCamera)
        decodeCameraFov(timestampUs, message, store.vehicle(message.sysid));
    else if (message.msgid == MAVLINK_MSG_ID_CAMERA_SETTINGS && fromCamera)
        decodeCameraSettings(timestampUs, message, store.vehicle(message.sysid));
    else if (message.msgid == MAVLINK_MSG_ID_COMMAND_ACK && fromCamera)
        decodeZoomAnswer(timestampUs, message, store.vehicle(message.sysid));
}

MessageLevel levelOf(std::uint8_t mavSeverity)
{
    if (mavSeverity <= MAV_SEVERITY_ERROR)
        return MessageLevel::Error;
    return mavSeverity == MAV_SEVERITY_WARNING ? MessageLevel::Warning : MessageLevel::Info;
}

void decodeText(std::int64_t timestampUs, const mavlink_message_t &message, VehicleData &vehicle)
{
    mavlink_statustext_t data;
    mavlink_msg_statustext_decode(&message, &data);
    // The text has no terminating zero when it fills the whole field.
    const std::string text(data.text, std::find(std::begin(data.text), std::end(data.text), '\0'));

    MessageSample *newest = vehicle.messages.newest();
    if (data.id != 0 && data.chunk_seq > 0 && newest && newest->partGroup == data.id) {
        newest->text += text;
        return;
    }
    vehicle.messages.append({
        .timestampUs = timestampUs,
        .level = levelOf(data.severity),
        .text = text,
        .partGroup = data.id,
    });
}

} // namespace

void decodeMessage(std::int64_t timestampUs, const mavlink_message_t &message, FlightStore &store)
{
    decodeCameraMessage(timestampUs, message, store);
    if (message.compid != MAV_COMP_ID_AUTOPILOT1)
        return;

    VehicleData &vehicle = store.vehicle(message.sysid);
    vehicle.packets.append({.timestampUs = timestampUs, .sequence = message.seq});

    switch (message.msgid) {
    case MAVLINK_MSG_ID_HEARTBEAT:
        decodeHeartbeat(timestampUs, message, vehicle);
        break;
    case MAVLINK_MSG_ID_GLOBAL_POSITION_INT:
        decodePosition(timestampUs, message, vehicle);
        break;
    case MAVLINK_MSG_ID_ATTITUDE:
        decodeAttitude(timestampUs, message, vehicle);
        break;
    case MAVLINK_MSG_ID_SYS_STATUS:
        decodeBattery(timestampUs, message, vehicle);
        break;
    case MAVLINK_MSG_ID_GPS_RAW_INT:
        decodeGps(timestampUs, message, vehicle);
        break;
    case MAVLINK_MSG_ID_CAMERA_FEEDBACK:
        decodePhoto(timestampUs, message, vehicle);
        break;
    case MAVLINK_MSG_ID_STATUSTEXT:
        decodeText(timestampUs, message, vehicle);
        break;
    default:
        break;
    }
}

std::optional<std::uint32_t> uptimeMs(const mavlink_message_t &message)
{
    if (message.compid != MAV_COMP_ID_AUTOPILOT1)
        return std::nullopt;
    if (message.msgid == MAVLINK_MSG_ID_ATTITUDE)
        return mavlink_msg_attitude_get_time_boot_ms(&message);
    if (message.msgid == MAVLINK_MSG_ID_GLOBAL_POSITION_INT)
        return mavlink_msg_global_position_int_get_time_boot_ms(&message);
    return std::nullopt;
}

} // namespace groundseen
