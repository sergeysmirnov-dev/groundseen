// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "analysis/route_check.h"

#include "core/area.h"
#include "core/link_quality.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace groundseen {

namespace {

// Lower than this the drone stands on the ground or is about to.
constexpr double kAirborneM = 1;

struct FlownPlace {
    std::int64_t timestampUs = 0;
    GroundPoint place;
    double heightM = 0;
};

std::vector<FlownPlace> flownPlaces(const VehicleData &vehicle, const LocalFrame &frame)
{
    std::vector<FlownPlace> places;
    for (const PositionSample &position : vehicle.positions.samples()) {
        const MotionSample *motion = vehicle.motion.latestAt(position.timestampUs);
        if (motion && motion->altitudeAboveHomeM > kAirborneM) {
            places.push_back({position.timestampUs,
                              frame.toGround({position.latitudeDeg, position.longitudeDeg}),
                              motion->altitudeAboveHomeM});
        }
    }
    return places;
}

double distanceM(const GroundPoint &a, const GroundPoint &b)
{
    return std::hypot(a.eastM - b.eastM, a.northM - b.northM);
}

// The nearest place on a straight line, as a share of the way between its ends.
double nearestShare(const GroundPoint &from, const GroundPoint &to, const GroundPoint &point)
{
    const double eastM = to.eastM - from.eastM;
    const double northM = to.northM - from.northM;
    const double squareM2 = eastM * eastM + northM * northM;
    if (squareM2 == 0)
        return 0;
    const double share =
        ((point.eastM - from.eastM) * eastM + (point.northM - from.northM) * northM) / squareM2;
    return std::clamp(share, 0.0, 1.0);
}

GroundPoint between(const GroundPoint &from, const GroundPoint &to, double share)
{
    return {std::lerp(from.eastM, to.eastM, share), std::lerp(from.northM, to.northM, share)};
}

RoutePointCheck checkPoint(const std::vector<FlownPlace> &flown, const GroundPoint &point)
{
    RoutePointCheck best{.distanceM = std::numeric_limits<double>::infinity()};
    for (std::size_t i = 0; i < flown.size(); ++i) {
        const FlownPlace &to = flown[i];
        const bool connected = i > 0 && to.timestampUs - flown[i - 1].timestampUs <= kLinkTimeoutUs;
        const FlownPlace &from = connected ? flown[i - 1] : to;
        const double share = nearestShare(from.place, to.place, point);
        const double awayM = distanceM(between(from.place, to.place, share), point);
        // The first visit counts, not a closer look on the way home.
        if (best.reached && awayM > kReachedWithinM)
            break;
        if (awayM < best.distanceM) {
            best = {.reached = awayM <= kReachedWithinM,
                    .distanceM = awayM,
                    .heightM = std::lerp(from.heightM, to.heightM, share),
                    .timestampUs = from.timestampUs
                                   + std::int64_t(share * double(to.timestampUs - from.timestampUs))};
        }
    }
    return best;
}

double distanceToLineM(const std::vector<GroundPoint> &line, const GroundPoint &point)
{
    double nearestM = std::numeric_limits<double>::infinity();
    for (std::size_t i = 1; i < line.size(); ++i) {
        const double share = nearestShare(line[i - 1], line[i], point);
        nearestM = std::min(nearestM, distanceM(between(line[i - 1], line[i], share), point));
    }
    return nearestM;
}

} // namespace

RouteCheck checkRoute(const VehicleData &vehicle, const Route &route)
{
    RouteCheck check;
    if (route.points.empty())
        return check;
    const LocalFrame frame(route.points.front().place);
    const std::vector<FlownPlace> flown = flownPlaces(vehicle, frame);
    if (flown.empty())
        return check;

    std::vector<GroundPoint> line;
    std::optional<TimeRange> onRoute;
    for (const RoutePoint &point : route.points) {
        line.push_back(frame.toGround(point.place));
        const RoutePointCheck &result = check.points.emplace_back(checkPoint(flown, line.back()));
        if (!result.reached)
            continue;
        if (!onRoute)
            onRoute = TimeRange{result.timestampUs, result.timestampUs};
        onRoute->startUs = std::min(onRoute->startUs, result.timestampUs);
        onRoute->endUs = std::max(onRoute->endUs, result.timestampUs);
    }
    if (!onRoute || onRoute->startUs == onRoute->endUs)
        return check;
    for (const FlownPlace &place : flown) {
        if (!contains(*onRoute, place.timestampUs))
            continue;
        const double awayM = distanceToLineM(line, place.place);
        if (!check.farthest || awayM > check.farthest->distanceM)
            check.farthest = {awayM, place.timestampUs};
    }
    return check;
}

std::vector<TimeRange> fenceExits(const VehicleData &vehicle, std::span<const GeoPoint> corners)
{
    std::vector<TimeRange> exits;
    if (corners.size() < 3)
        return exits;
    const LocalFrame frame(corners.front());
    std::vector<GroundPoint> area;
    for (const GeoPoint &corner : corners)
        area.push_back(frame.toGround(corner));

    bool outside = false;
    for (const FlownPlace &place : flownPlaces(vehicle, frame)) {
        const bool wasOutside = outside;
        outside = !contains(area, place.place);
        if (outside && !wasOutside)
            exits.push_back({place.timestampUs, place.timestampUs});
        else if (outside || wasOutside)
            exits.back().endUs = place.timestampUs;
    }
    return exits;
}

} // namespace groundseen
