// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "core/ground.h"
#include "core/route.h"

#include <optional>
#include <vector>

namespace groundseen {

struct Clearance {
    double heightM = 0; // above the ground
    int toPoint = 0; // on the way to this point of the route, or at the first one
};

struct RouteClearance {
    std::vector<double> pointsM; // height above the ground at each point
    Clearance lowest;
    Clearance highest;
};

// Heights of a route above the ground on straight lines between its points. The way from the
// takeoff point is included when it is known, otherwise the drone takes off below the first
// point. The way home is not: its height is set in the drone.
[[nodiscard]] std::optional<RouteClearance> clearanceOf(const Route &route, const std::optional<GeoPoint> &takeoff,
                                                        const LocalFrame &frame, const Ground &ground);

} // namespace groundseen
