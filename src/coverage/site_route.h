// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "coverage/coverage_grid.h"

#include <span>
#include <vector>

namespace groundseen {

// Points of a route that covers an area with parallel strips, there and back. The strips go
// along the longest side, because turns take time. The area is a polygon.
[[nodiscard]] std::vector<GroundPoint> routeOver(std::span<const GroundPoint> area, double stripM);

// The same only over the gaps. Every gap gets strips of its own, and the nearest one is always
// flown next, beginning from the given point. Two points for each strip.
[[nodiscard]] std::vector<GroundPoint> routeOver(const CoverageGrid &grid, std::span<const CoverageGap> gaps,
                                                 double stripM, const GroundPoint &start);

} // namespace groundseen
