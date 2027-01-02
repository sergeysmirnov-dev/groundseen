// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"

#include <mavlink/ardupilotmega/mavlink.h>

#include <cstdint>
#include <optional>

namespace groundseen {

// Converts a message to plain units and adds it to the store. This is the only place
// that knows how MAVLink scales its values and marks unknown ones.
// Only the autopilot, the first gimbal and the first camera are read: a log also contains
// the ground station and other devices.
void decodeMessage(std::int64_t timestampUs, const mavlink_message_t &message, FlightStore &store);

// How long the autopilot has been running, if the message says it. Goes back when the autopilot restarts.
[[nodiscard]] std::optional<std::uint32_t> uptimeMs(const mavlink_message_t &message);

} // namespace groundseen
