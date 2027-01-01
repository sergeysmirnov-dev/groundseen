// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <mavlink/ardupilotmega/mavlink.h>

#include <array>
#include <cstdint>

namespace groundseen {

// One MAV_CMD for the autopilot. Parameters are numbered as in the MAVLink documentation,
// so params[6] is param7.
struct Command {
    std::uint16_t id = 0;
    std::array<double, 7> params{};
    // Params 5 to 7 are latitude, longitude and height above home. Such a command is sent in
    // another message, where the coordinates keep their full precision.
    bool hasPlace = false;
};

[[nodiscard]] Command setModeCommand(std::uint32_t customMode);
[[nodiscard]] Command armCommand();
[[nodiscard]] Command takeOffCommand(double heightM);
// Also switches the vehicle to the mode in which it accepts such commands.
[[nodiscard]] Command flyToCommand(double latitudeDeg, double longitudeDeg, double heightM);
// Angles from the horizon, up is positive, and from the nose of the vehicle, right is positive.
[[nodiscard]] Command aimCameraCommand(double pitchDeg, double yawDeg);
// Keeps the camera on a place while the vehicle moves.
[[nodiscard]] Command watchPlaceCommand(double latitudeDeg, double longitudeDeg, double heightM);
// 1 zooms in, -1 out, until 0 stops it.
[[nodiscard]] Command zoomCameraCommand(int direction);
// Flies the stored route, or goes on after a pause.
[[nodiscard]] Command startRouteCommand();
// Only for the drawn area: limits of height and distance in the settings of the drone stay as
// they are. The autopilot forgets it after a restart.
[[nodiscard]] Command fenceCommand(bool active);
// Asks the autopilot to send a message regularly.
[[nodiscard]] Command messageIntervalCommand(std::uint32_t messageId, double intervalS);

// Along the axes of the vehicle. A positive turn is clockwise, seen from above.
struct Speeds {
    double forwardMps = 0;
    double rightMps = 0;
    double upMps = 0;
    double turnDegPerS = 0;

    bool operator==(const Speeds &) const = default;
};

// Attempt counts from zero: the autopilot can tell a repeated command from a new one.
// The sender numbers belong to this station.
[[nodiscard]] mavlink_message_t packCommand(const Command &command, std::uint8_t targetSystemId,
                                            int attempt, std::uint8_t systemId, std::uint8_t componentId);

// Not answered by the autopilot. Works in the Guided mode and has to be repeated: without new
// messages the vehicle stops after a while.
[[nodiscard]] mavlink_message_t packSpeeds(const Speeds &speeds, std::uint8_t targetSystemId,
                                           std::uint8_t systemId, std::uint8_t componentId);

} // namespace groundseen
