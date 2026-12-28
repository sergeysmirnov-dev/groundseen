// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/site_route.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace groundseen {

std::vector<GroundPoint> routeOver(std::span<const GroundPoint> area, double stripM)
{
    std::vector<GroundPoint> route;
    if (area.size() < 3 || !(stripM > 0))
        return route;

    GroundPoint along{0, 0};
    double longestM = 0;
    for (std::size_t i = 0, j = area.size() - 1; i < area.size(); j = i++) {
        const GroundPoint side{area[i].eastM - area[j].eastM, area[i].northM - area[j].northM};
        const double sideM = std::hypot(side.eastM, side.northM);
        if (sideM > longestM) {
            longestM = sideM;
            along = {side.eastM / sideM, side.northM / sideM};
        }
    }
    if (longestM == 0)
        return route;

    // The same corners, measured along the strips and across them.
    struct Corner {
        double alongM = 0;
        double acrossM = 0;
    };
    std::vector<Corner> corners;
    double firstM = std::numeric_limits<double>::infinity();
    double lastM = -firstM;
    for (const GroundPoint &point : area) {
        corners.push_back({point.eastM * along.eastM + point.northM * along.northM,
                           point.northM * along.eastM - point.eastM * along.northM});
        firstM = std::min(firstM, corners.back().acrossM);
        lastM = std::max(lastM, corners.back().acrossM);
    }

    const int count = std::max(1, int(std::ceil((lastM - firstM) / stripM - 1e-6)));
    for (int strip = 0; strip < count; ++strip) {
        // Narrower strips than asked leave no rest at the end.
        const double acrossM = firstM + (lastM - firstM) * (strip + 0.5) / count;
        double startM = std::numeric_limits<double>::infinity();
        double endM = -startM;
        for (std::size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
            const Corner &a = corners[j];
            const Corner &b = corners[i];
            if ((a.acrossM > acrossM) == (b.acrossM > acrossM))
                continue;
            const double alongM =
                a.alongM + (b.alongM - a.alongM) * (acrossM - a.acrossM) / (b.acrossM - a.acrossM);
            startM = std::min(startM, alongM);
            endM = std::max(endM, alongM);
        }
        if (startM > endM)
            continue;
        if (strip % 2 == 1)
            std::swap(startM, endM);
        for (const double alongM : {startM, endM}) {
            route.push_back({alongM * along.eastM - acrossM * along.northM,
                             alongM * along.northM + acrossM * along.eastM});
        }
    }
    return route;
}

} // namespace groundseen
