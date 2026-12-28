// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/area.h"

namespace groundseen {

namespace {

// Positive when the point is to the left of the line from a to b.
double sideOf(const GroundPoint &a, const GroundPoint &b, const GroundPoint &point)
{
    return (b.eastM - a.eastM) * (point.northM - a.northM) - (b.northM - a.northM) * (point.eastM - a.eastM);
}

bool cross(const GroundPoint &a, const GroundPoint &b, const GroundPoint &c, const GroundPoint &d)
{
    return (sideOf(a, b, c) > 0) != (sideOf(a, b, d) > 0) && (sideOf(c, d, a) > 0) != (sideOf(c, d, b) > 0);
}

} // namespace

bool contains(std::span<const GroundPoint> area, const GroundPoint &point)
{
    // Counts how many sides lie to the east: an odd number means inside.
    bool inside = false;
    for (std::size_t i = 0, j = area.size() - 1; i < area.size(); j = i++) {
        const GroundPoint &a = area[i];
        const GroundPoint &b = area[j];
        if ((a.northM > point.northM) == (b.northM > point.northM))
            continue;
        const double eastM =
            a.eastM + (b.eastM - a.eastM) * (point.northM - a.northM) / (b.northM - a.northM);
        if (point.eastM < eastM)
            inside = !inside;
    }
    return inside;
}

bool containsLine(std::span<const GroundPoint> area, const GroundPoint &from, const GroundPoint &to)
{
    if (!contains(area, from) || !contains(area, to))
        return false;
    for (std::size_t i = 0, j = area.size() - 1; i < area.size(); j = i++) {
        if (cross(from, to, area[j], area[i]))
            return false;
    }
    return true;
}

} // namespace groundseen
