// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "analysis/route_clearance.h"

#include <algorithm>
#include <cmath>

namespace groundseen {

std::optional<RouteClearance> clearanceOf(const Route &route, const std::optional<GeoPoint> &takeoff,
                                          const LocalFrame &frame, const Ground &ground)
{
    if (route.points.empty())
        return std::nullopt;

    struct Place {
        GroundPoint point;
        double heightM = 0;
    };
    const RoutePoint &first = route.points.front();
    // The drone climbs to the height of the first point and only then flies to it.
    Place from{frame.toGround(takeoff.value_or(first.place)), first.heightM};
    const double takeoffGroundM = ground.heightM(from.point);
    const auto aboveGroundM = [&](const Place &place) {
        return place.heightM + takeoffGroundM - ground.heightM(place.point);
    };

    RouteClearance result;
    result.lowest = result.highest = {.heightM = aboveGroundM(from)};
    for (std::size_t i = 0; i < route.points.size(); ++i) {
        const Place to{frame.toGround(route.points[i].place), route.points[i].heightM};
        const double wayM = std::hypot(to.point.eastM - from.point.eastM, to.point.northM - from.point.northM);
        const int steps = std::max(1, int(std::ceil(wayM / (ground.stepM() / 2))));
        for (int step = 1; step <= steps; ++step) {
            const double share = double(step) / steps;
            const double heightM = aboveGroundM({{std::lerp(from.point.eastM, to.point.eastM, share),
                                                  std::lerp(from.point.northM, to.point.northM, share)},
                                                 std::lerp(from.heightM, to.heightM, share)});
            if (heightM < result.lowest.heightM)
                result.lowest = {heightM, int(i)};
            if (heightM > result.highest.heightM)
                result.highest = {heightM, int(i)};
        }
        result.pointsM.push_back(aboveGroundM(to));
        from = to;
    }
    return result;
}

} // namespace groundseen
