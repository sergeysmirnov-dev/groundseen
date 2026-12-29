// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/site_route.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
#include <utility>

namespace groundseen {

namespace {

// The same place, measured along a direction and across it.
struct Turned {
    double alongM = 0;
    double acrossM = 0;
};

Turned turned(const GroundPoint &point, const GroundPoint &along)
{
    return {.alongM = point.eastM * along.eastM + point.northM * along.northM,
            .acrossM = point.northM * along.eastM - point.eastM * along.northM};
}

GroundPoint turnedBack(const Turned &place, const GroundPoint &along)
{
    return {.eastM = place.alongM * along.eastM - place.acrossM * along.northM,
            .northM = place.alongM * along.northM + place.acrossM * along.eastM};
}

struct Strip {
    GroundPoint from;
    GroundPoint to;
};

double distanceM(const GroundPoint &a, const GroundPoint &b)
{
    return std::hypot(a.eastM - b.eastM, a.northM - b.northM);
}

bool isOver(const Strip &strip, const GroundPoint &place, double stripM)
{
    const double lengthM = distanceM(strip.from, strip.to);
    const GroundPoint along{(strip.to.eastM - strip.from.eastM) / lengthM,
                            (strip.to.northM - strip.from.northM) / lengthM};
    const Turned offset =
        turned({place.eastM - strip.from.eastM, place.northM - strip.from.northM}, along);
    return offset.alongM >= 0 && offset.alongM <= lengthM && std::abs(offset.acrossM) <= stripM / 2;
}

// Where the gap is the narrowest it needs the fewest strips.
GroundPoint directionFor(std::span<const GroundPoint> places)
{
    constexpr int stepDeg = 5;
    GroundPoint best;
    double narrowestM = std::numeric_limits<double>::infinity();
    for (int angleDeg = 0; angleDeg < 180; angleDeg += stepDeg) {
        const double angle = angleDeg * std::numbers::pi / 180;
        const GroundPoint along{std::cos(angle), std::sin(angle)};
        double firstM = std::numeric_limits<double>::infinity();
        double lastM = -firstM;
        for (const GroundPoint &place : places) {
            const double acrossM = turned(place, along).acrossM;
            firstM = std::min(firstM, acrossM);
            lastM = std::max(lastM, acrossM);
        }
        // Rounding must not choose between equal directions.
        if (lastM - firstM < narrowestM - 1e-6) {
            narrowestM = lastM - firstM;
            best = along;
        }
    }
    return best;
}

// False if there would be more strips than allowed.
bool addStrips(std::vector<Strip> &strips, std::span<const GroundPoint> places, double cellM, double stripM,
               std::size_t maxStrips)
{
    const GroundPoint along = directionFor(places);
    std::vector<Turned> cells;
    cells.reserve(places.size());
    std::ranges::transform(places, std::back_inserter(cells),
                           [&along](const GroundPoint &place) { return turned(place, along); });
    const auto [first, last] = std::ranges::minmax(cells, {}, &Turned::acrossM);
    const double firstM = first.acrossM - cellM / 2;
    const double widthM = last.acrossM - first.acrossM + cellM;
    const double neededCount = std::max(1.0, std::ceil(widthM / stripM - 1e-6));
    if (neededCount > double(maxStrips))
        return false;
    const int count = int(neededCount);

    // Several strips go over one cell when they are narrower than it.
    const double cellAcrossM = cellM * (std::abs(along.eastM) + std::abs(along.northM));
    const int reach = int(std::ceil(std::max(0.0, cellAcrossM * count / widthM - 1) / 2));
    const double breakM = std::max(stripM, 1.5 * cellM);

    std::vector<std::vector<double>> alongs;
    alongs.resize(std::size_t(count));
    for (const Turned &cell : cells) {
        const int strip = std::clamp(int((cell.acrossM - firstM) * count / widthM), 0, count - 1);
        for (int i = std::max(0, strip - reach); i <= std::min(count - 1, strip + reach); ++i)
            alongs[std::size_t(i)].push_back(cell.alongM);
    }
    for (int strip = 0; strip < count; ++strip) {
        std::vector<double> &line = alongs[std::size_t(strip)];
        std::ranges::sort(line);
        const double acrossM = firstM + widthM * (strip + 0.5) / count;
        for (std::size_t i = 0; i < line.size();) {
            const double startM = line[i];
            while (++i < line.size() && line[i] - line[i - 1] <= breakM) { }
            // Wind and GPS move the drone, so it should not turn right at the edge of a small gap.
            const double middleM = (startM + line[i - 1]) / 2;
            const double halfM = std::max((line[i - 1] - startM + cellM) / 2, stripM / 4);
            strips.push_back({.from = turnedBack({middleM - halfM, acrossM}, along),
                              .to = turnedBack({middleM + halfM, acrossM}, along)});
            if (strips.size() > maxStrips)
                return false;
        }
    }
    return true;
}

} // namespace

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

    std::vector<Turned> corners;
    double firstM = std::numeric_limits<double>::infinity();
    double lastM = -firstM;
    for (const GroundPoint &point : area) {
        corners.push_back(turned(point, along));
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
            const Turned &a = corners[j];
            const Turned &b = corners[i];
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
        for (const double alongM : {startM, endM})
            route.push_back(turnedBack({alongM, acrossM}, along));
    }
    return route;
}

std::optional<std::vector<GroundPoint>> routeOver(const CoverageGrid &grid, std::span<const CoverageGap> gaps,
                                                  double stripM, const GroundPoint &start, std::size_t maxStrips)
{
    std::vector<GroundPoint> route;
    if (!(stripM > 0))
        return route;

    std::vector<Strip> strips;
    std::vector<GroundPoint> places;
    for (const CoverageGap &gap : gaps) {
        places.clear();
        for (const std::size_t cell : gap.cells) {
            const GroundPoint place = grid.centerOf(int(cell % std::size_t(grid.columns)),
                                                    int(cell / std::size_t(grid.columns)));
            // Strips of a larger gap often pass over small ones next to it.
            if (std::ranges::none_of(strips, [&](const Strip &strip) { return isOver(strip, place, stripM); }))
                places.push_back(place);
        }
        if (places.size() >= kMinGapCells && !addStrips(strips, places, grid.cellM, stripM, maxStrips))
            return std::nullopt;
    }

    GroundPoint position = start;
    while (!strips.empty()) {
        const auto distanceTo = [&position](const Strip &strip) {
            return std::min(distanceM(position, strip.from), distanceM(position, strip.to));
        };
        const auto next = std::ranges::min_element(strips, {}, distanceTo);
        if (distanceM(position, next->to) < distanceM(position, next->from))
            std::swap(next->from, next->to);
        route.push_back(next->from);
        route.push_back(next->to);
        position = next->to;
        strips.erase(next);
    }
    return route;
}

} // namespace groundseen
