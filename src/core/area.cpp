// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/area.h"

#include <algorithm>
#include <cmath>
#include <vector>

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

double sizeM2Of(std::span<const GroundPoint> area)
{
    double doubleArea = 0;
    for (std::size_t i = 2; i < area.size(); ++i)
        doubleArea += sideOf(area[0], area[i - 1], area[i]);
    return std::abs(doubleArea) / 2;
}

GroundPoint namePlaceOf(std::span<const GroundPoint> area)
{
    // Counted from the first corner, so that large coordinates do not spoil the result.
    const GroundPoint origin = area.front();
    double doubleArea = 0;
    double eastM = 0;
    double northM = 0;
    for (std::size_t i = 0, j = area.size() - 1; i < area.size(); j = i++) {
        const GroundPoint a{area[j].eastM - origin.eastM, area[j].northM - origin.northM};
        const GroundPoint b{area[i].eastM - origin.eastM, area[i].northM - origin.northM};
        const double part = a.eastM * b.northM - b.eastM * a.northM;
        doubleArea += part;
        eastM += (a.eastM + b.eastM) * part;
        northM += (a.northM + b.northM) * part;
    }
    if (std::abs(doubleArea) < 1e-6)
        return origin;
    const GroundPoint center{origin.eastM + eastM / (3 * doubleArea), origin.northM + northM / (3 * doubleArea)};
    if (contains(area, center))
        return center;

    // The area is bent around its centre. The middle of its widest part at the same height is inside.
    std::vector<double> crossings;
    for (std::size_t i = 0, j = area.size() - 1; i < area.size(); j = i++) {
        const GroundPoint &a = area[i];
        const GroundPoint &b = area[j];
        if ((a.northM > center.northM) != (b.northM > center.northM))
            crossings.push_back(a.eastM + (b.eastM - a.eastM) * (center.northM - a.northM) / (b.northM - a.northM));
    }
    std::ranges::sort(crossings);
    GroundPoint widest = origin;
    double widthM = 0;
    for (std::size_t i = 1; i < crossings.size(); i += 2) {
        if (crossings[i] - crossings[i - 1] > widthM) {
            widthM = crossings[i] - crossings[i - 1];
            widest = {(crossings[i] + crossings[i - 1]) / 2, center.northM};
        }
    }
    return widest;
}

} // namespace groundseen
