// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "coverage/camera_view.h"

#include <span>
#include <vector>

namespace groundseen {

// Square cells over an area. Row 0 is the northern one, like in a picture.
struct CoverageGrid {
    GroundPoint northWest;
    double cellM = 1;
    int columns = 0;
    int rows = 0;
    // Finest detail for each cell. Infinity: never in the frame. NaN: outside the site.
    std::vector<float> cmPerPixel;

    [[nodiscard]] GroundPoint centerOf(int column, int row) const;
};

// The site is a polygon. Without one the grid takes everything that was in the frame.
[[nodiscard]] CoverageGrid coverageOf(std::span<const CameraView> views, std::span<const GroundPoint> site,
                                      const Ground &ground = {});

// Smaller gaps are mostly uneven edges of the frames.
inline constexpr std::size_t kMinGapCells = 4;

// A connected part of the site that was not filmed with the required detail.
struct CoverageGap {
    double areaM2 = 0;
    GroundPoint center; // always inside the gap
    std::vector<std::size_t> cells; // indexes in the grid
};

struct CoverageSummary {
    double detailedM2 = 0; // filmed with the required detail
    double coarseM2 = 0;   // filmed, but with less detail
    double missedM2 = 0;   // never in the frame
    std::vector<CoverageGap> gaps; // the largest first

    [[nodiscard]] double areaM2() const { return detailedM2 + coarseM2 + missedM2; }
};

[[nodiscard]] CoverageSummary summaryOf(const CoverageGrid &grid, double requiredCmPerPixel);

} // namespace groundseen
