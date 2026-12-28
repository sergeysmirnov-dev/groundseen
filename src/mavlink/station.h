// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <mavlink/ardupilotmega/mavlink.h>

#include <cstdint>

namespace groundseen {

// Usual numbers of a ground station.
inline constexpr std::uint8_t kStationSystemId = 255;
inline constexpr std::uint8_t kStationComponentId = MAV_COMP_ID_MISSIONPLANNER;

} // namespace groundseen
