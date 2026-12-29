// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"

namespace groundseen {

// Distance over the ground between two positions.
[[nodiscard]] double distanceM(const PositionSample &a, const PositionSample &b);

// How the drone moved over the ground in about a second around the moment. Some recordings have only positions.
struct Course {
    double speedMps = 0;
    double directionDeg = 0; // from the north, means nothing without speed
};
[[nodiscard]] Course courseAt(const TimeSeries<PositionSample> &positions, std::int64_t timestampUs);

struct GeoPoint {
    double latitudeDeg = 0;
    double longitudeDeg = 0;

    bool operator==(const GeoPoint &) const = default;
};

// A place on the ground in metres from the origin of a local frame.
struct GroundPoint {
    double eastM = 0;
    double northM = 0;
};

// Replaces the Earth around the origin by a flat grid of metres. Good for distances up to
// tens of kilometres.
class LocalFrame
{
public:
    LocalFrame() = default;
    explicit LocalFrame(const GeoPoint &origin);

    [[nodiscard]] GroundPoint toGround(const GeoPoint &point) const;
    [[nodiscard]] GeoPoint toGeo(const GroundPoint &point) const;

private:
    GeoPoint m_origin;
    double m_metersPerDegreeEast = 1;
};

} // namespace groundseen
