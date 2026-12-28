// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <vector>

namespace groundseen {

struct RoutePoint {
    GeoPoint place;
    double heightM = 0; // above the takeoff point

    bool operator==(const RoutePoint &) const = default;
};

// What the operator wants the drone to fly. It starts with a takeoff to the height of the
// first point.
struct Route {
    std::vector<RoutePoint> points;
    double speedMps = 0; // 0 leaves the speed to the autopilot
    bool returnsHome = true;

    bool operator==(const Route &) const = default;
};

} // namespace groundseen
