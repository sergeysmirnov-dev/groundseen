// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/commands.h"

#include <cmath>
#include <limits>
#include <numbers>

namespace groundseen {

Command setModeCommand(std::uint32_t customMode)
{
    return {.id = MAV_CMD_DO_SET_MODE, .params = {MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, double(customMode)}};
}

Command armCommand()
{
    // The second parameter stays zero: the safety checks of the autopilot are never skipped.
    return {.id = MAV_CMD_COMPONENT_ARM_DISARM, .params = {1}};
}

Command takeOffCommand(double heightM)
{
    return {.id = MAV_CMD_NAV_TAKEOFF, .params = {0, 0, 0, 0, 0, 0, heightM}};
}

Command flyToCommand(double latitudeDeg, double longitudeDeg, double heightM)
{
    constexpr double defaultSpeed = -1;
    constexpr double keepYaw = std::numeric_limits<double>::quiet_NaN();
    return {.id = MAV_CMD_DO_REPOSITION,
            .params = {defaultSpeed, MAV_DO_REPOSITION_FLAGS_CHANGE_MODE, 0, keepYaw, latitudeDeg,
                       longitudeDeg, heightM},
            .hasPlace = true};
}

Command aimCameraCommand(double pitchDeg, double yawDeg)
{
    constexpr double anySpeed = std::numeric_limits<double>::quiet_NaN();
    // Without flags the camera turns together with the vehicle. Gimbal 0 is the main one.
    return {.id = MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW, .params = {pitchDeg, yawDeg, anySpeed, anySpeed}};
}

Command watchPlaceCommand(double latitudeDeg, double longitudeDeg, double heightM)
{
    return {.id = MAV_CMD_DO_SET_ROI_LOCATION,
            .params = {0, 0, 0, 0, latitudeDeg, longitudeDeg, heightM},
            .hasPlace = true};
}

Command zoomCameraCommand(int direction)
{
    return {.id = MAV_CMD_SET_CAMERA_ZOOM, .params = {ZOOM_TYPE_CONTINUOUS, double(direction)}};
}

Command startRouteCommand()
{
    return {.id = MAV_CMD_MISSION_START};
}

Command fenceCommand(bool active)
{
    return {.id = MAV_CMD_DO_FENCE_ENABLE, .params = {active ? 1.0 : 0.0, FENCE_TYPE_POLYGON}};
}

Command messageIntervalCommand(std::uint32_t messageId, double intervalS)
{
    return {.id = MAV_CMD_SET_MESSAGE_INTERVAL, .params = {double(messageId), intervalS * 1e6}};
}

mavlink_message_t packCommand(const Command &command, std::uint8_t targetSystemId, int attempt,
                              std::uint8_t systemId, std::uint8_t componentId)
{
    const auto param = [&command](int number) { return float(command.params[std::size_t(number - 1)]); };
    mavlink_message_t message{};
    if (command.hasPlace) {
        mavlink_msg_command_int_pack(systemId, componentId, &message, targetSystemId, MAV_COMP_ID_AUTOPILOT1,
                                     MAV_FRAME_GLOBAL_RELATIVE_ALT, command.id, 0, 0, param(1), param(2),
                                     param(3), param(4), std::int32_t(std::lround(command.params[4] * 1e7)),
                                     std::int32_t(std::lround(command.params[5] * 1e7)), param(7));
    } else {
        mavlink_msg_command_long_pack(systemId, componentId, &message, targetSystemId, MAV_COMP_ID_AUTOPILOT1,
                                      command.id, std::uint8_t(attempt), param(1), param(2), param(3), param(4),
                                      param(5), param(6), param(7));
    }
    return message;
}

mavlink_message_t packSpeeds(const Speeds &speeds, std::uint8_t targetSystemId, std::uint8_t systemId,
                             std::uint8_t componentId)
{
    constexpr std::uint16_t onlySpeeds = POSITION_TARGET_TYPEMASK_X_IGNORE | POSITION_TARGET_TYPEMASK_Y_IGNORE
        | POSITION_TARGET_TYPEMASK_Z_IGNORE | POSITION_TARGET_TYPEMASK_AX_IGNORE
        | POSITION_TARGET_TYPEMASK_AY_IGNORE | POSITION_TARGET_TYPEMASK_AZ_IGNORE
        | POSITION_TARGET_TYPEMASK_YAW_IGNORE;
    const double turnRadPerS = speeds.turnDegPerS * std::numbers::pi / 180;
    mavlink_message_t message{};
    // ArduPilot documents the older name of this frame. The third axis points down.
    mavlink_msg_set_position_target_local_ned_pack(
        systemId, componentId, &message, 0, targetSystemId, MAV_COMP_ID_AUTOPILOT1, MAV_FRAME_BODY_OFFSET_NED,
        onlySpeeds, 0, 0, 0, float(speeds.forwardMps), float(speeds.rightMps), float(-speeds.upMps), 0, 0, 0, 0,
        float(turnRadPerS));
    return message;
}

} // namespace groundseen
