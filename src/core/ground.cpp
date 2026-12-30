// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/ground.h"

#include <algorithm>
#include <utility>

namespace groundseen {

Ground::Ground(const GroundPoint &southWest, double stepM, int columns, std::vector<float> heightsM)
    : m_southWest(southWest),
      m_stepM(stepM),
      m_columns(columns),
      m_rows(int(heightsM.size()) / columns),
      m_heightsM(std::move(heightsM))
{
    const auto [lowest, highest] = std::ranges::minmax(m_heightsM);
    m_lowestM = lowest;
    m_highestM = highest;
}

double Ground::heightM(const GroundPoint &place) const
{
    if (isFlat())
        return 0;
    const double column = std::clamp((place.eastM - m_southWest.eastM) / m_stepM, 0.0, m_columns - 1.0);
    const double row = std::clamp((place.northM - m_southWest.northM) / m_stepM, 0.0, m_rows - 1.0);
    const int west = std::min(int(column), m_columns - 2);
    const int south = std::min(int(row), m_rows - 2);
    const float *lower = &m_heightsM[std::size_t(south) * std::size_t(m_columns) + std::size_t(west)];
    const float *upper = lower + m_columns;
    const double east = column - west;
    const double lowerM = lower[0] + (lower[1] - lower[0]) * east;
    const double upperM = upper[0] + (upper[1] - upper[0]) * east;
    return lowerM + (upperM - lowerM) * (row - south);
}

std::optional<double> GroundMap::heightAboveGroundM(const GeoPoint &place, double altitudeM) const
{
    return ground ? std::optional(altitudeM - ground->heightM(frame.toGround(place))) : std::nullopt;
}

} // namespace groundseen
