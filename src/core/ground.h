// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <memory>
#include <optional>
#include <vector>

namespace groundseen {

// Height of the ground above the takeoff point, like the height of a drone in its telemetry.
// Without data the ground is flat.
class Ground
{
public:
    Ground() = default;
    // Heights of points on a square grid, row by row from the south-western corner. Needs at
    // least two rows and two columns.
    Ground(const GroundPoint &southWest, double stepM, int columns, std::vector<float> heightsM);

    // Outside the grid the ground stays as high as at its edge.
    [[nodiscard]] double heightM(const GroundPoint &place) const;

    [[nodiscard]] bool isFlat() const { return m_heightsM.empty(); }
    [[nodiscard]] double stepM() const { return m_stepM; }
    [[nodiscard]] double lowestM() const { return m_lowestM; }
    [[nodiscard]] double highestM() const { return m_highestM; }

private:
    GroundPoint m_southWest;
    double m_stepM = 1;
    int m_columns = 0;
    int m_rows = 0;
    std::vector<float> m_heightsM;
    double m_lowestM = 0;
    double m_highestM = 0;
};

// The ground and what its places are counted from.
struct GroundMap {
    std::shared_ptr<const Ground> ground; // none when the heights are not known
    LocalFrame frame;

    // Of something that is altitudeM higher than the takeoff point. Empty without heights.
    [[nodiscard]] std::optional<double> heightAboveGroundM(const GeoPoint &place, double altitudeM) const;
};

} // namespace groundseen
