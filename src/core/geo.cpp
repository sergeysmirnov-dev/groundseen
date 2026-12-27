// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/geo.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace groundseen {

namespace {

constexpr double kEarthRadiusM = 6'371'000;
constexpr double kRadiansPerDegree = std::numbers::pi / 180;
constexpr double kMetersPerDegreeNorth = kEarthRadiusM * kRadiansPerDegree;

} // namespace

double distanceM(const PositionSample &a, const PositionSample &b)
{

    // Haversine formula: stays exact for points close to each other.
    const double lat1 = a.latitudeDeg * kRadiansPerDegree;
    const double lat2 = b.latitudeDeg * kRadiansPerDegree;
    const double sinLat = std::sin((lat2 - lat1) / 2);
    const double sinLon = std::sin((b.longitudeDeg - a.longitudeDeg) * kRadiansPerDegree / 2);
    const double h = sinLat * sinLat + std::cos(lat1) * std::cos(lat2) * sinLon * sinLon;
    return 2 * kEarthRadiusM * std::asin(std::sqrt(std::min(h, 1.0)));
}

LocalFrame::LocalFrame(const GeoPoint &origin)
    : m_origin(origin),
      m_metersPerDegreeEast(kMetersPerDegreeNorth * std::cos(origin.latitudeDeg * kRadiansPerDegree))
{
}

GroundPoint LocalFrame::toGround(const GeoPoint &point) const
{
    // The remainder keeps the difference small on both sides of the 180 degree meridian.
    const double eastDeg = std::remainder(point.longitudeDeg - m_origin.longitudeDeg, 360.0);
    return {.eastM = eastDeg * m_metersPerDegreeEast,
            .northM = (point.latitudeDeg - m_origin.latitudeDeg) * kMetersPerDegreeNorth};
}

GeoPoint LocalFrame::toGeo(const GroundPoint &point) const
{
    const double longitudeDeg = m_origin.longitudeDeg + point.eastM / m_metersPerDegreeEast;
    return {.latitudeDeg = m_origin.latitudeDeg + point.northM / kMetersPerDegreeNorth,
            .longitudeDeg = std::remainder(longitudeDeg, 360.0)};
}

} // namespace groundseen
