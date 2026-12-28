// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"
#include "core/geo.h"
#include "core/route.h"

#include <optional>
#include <span>
#include <vector>

namespace groundseen {

// Comparison of a flight with its plan. Only the part of the recording in the air counts.
// Nothing is assumed about the time without a link.

struct RoutePointCheck {
    bool reached = false;
    double distanceM = 0; // over the ground, when the drone was closest
    double heightM = 0; // above the takeoff point at that moment
    std::int64_t timestampUs = 0;
};

struct RouteDeviation {
    double distanceM = 0;
    std::int64_t timestampUs = 0;
};

struct RouteCheck {
    std::vector<RoutePointCheck> points; // one for every point, empty when nothing was flown
    // Farthest from the line of the route, between the first and the last point reached.
    std::optional<RouteDeviation> farthest;
};

// GPS is wrong by two or three metres, and a drone cuts the corners a little.
inline constexpr double kReachedWithinM = 5;

[[nodiscard]] RouteCheck checkRoute(const VehicleData &vehicle, const Route &route);

// Periods outside the area, which needs at least three corners. The last one ends with the data.
[[nodiscard]] std::vector<TimeRange> fenceExits(const VehicleData &vehicle, std::span<const GeoPoint> corners);

} // namespace groundseen
