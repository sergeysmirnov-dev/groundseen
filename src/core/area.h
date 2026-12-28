// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <span>

namespace groundseen {

// Areas are polygons with at least three corners.

[[nodiscard]] bool contains(std::span<const GroundPoint> area, const GroundPoint &point);

// True when the whole straight line between the points is inside.
[[nodiscard]] bool containsLine(std::span<const GroundPoint> area, const GroundPoint &from, const GroundPoint &to);

} // namespace groundseen
