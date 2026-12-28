// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <span>
#include <vector>

namespace groundseen {

// Points of a route that covers an area with parallel strips, there and back. The strips go
// along the longest side, because turns take time. The area is a polygon.
[[nodiscard]] std::vector<GroundPoint> routeOver(std::span<const GroundPoint> area, double stripM);

} // namespace groundseen
