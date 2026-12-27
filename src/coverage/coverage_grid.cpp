// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/coverage_grid.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace groundseen {

namespace {

constexpr int kMaxCellsPerSide = 300;
constexpr double kMinCellM = 0.1;
// Smaller gaps are mostly uneven edges of the frames.
constexpr int kMinGapCells = 4;

constexpr float kMissed = std::numeric_limits<float>::infinity();
constexpr float kOutside = std::numeric_limits<float>::quiet_NaN();

struct Bounds {
    double west = std::numeric_limits<double>::infinity();
    double east = -std::numeric_limits<double>::infinity();
    double south = std::numeric_limits<double>::infinity();
    double north = -std::numeric_limits<double>::infinity();

    void include(const GroundPoint &point)
    {
        west = std::min(west, point.eastM);
        east = std::max(east, point.eastM);
        south = std::min(south, point.northM);
        north = std::max(north, point.northM);
    }
};

bool contains(std::span<const GroundPoint> polygon, const GroundPoint &point)
{
    // Counts how many sides lie to the east: an odd number means inside.
    bool inside = false;
    for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const GroundPoint &a = polygon[i];
        const GroundPoint &b = polygon[j];
        if ((a.northM > point.northM) == (b.northM > point.northM))
            continue;
        const double eastM =
            a.eastM + (b.eastM - a.eastM) * (point.northM - a.northM) / (b.northM - a.northM);
        if (point.eastM < eastM)
            inside = !inside;
    }
    return inside;
}

CoverageGrid emptyGrid(const Bounds &bounds)
{
    CoverageGrid grid;
    const double widthM = bounds.east - bounds.west;
    const double heightM = bounds.north - bounds.south;
    if (!(widthM > 0) || !(heightM > 0))
        return grid;
    grid.northWest = {.eastM = bounds.west, .northM = bounds.north};
    grid.cellM = std::max(std::max(widthM, heightM) / kMaxCellsPerSide, kMinCellM);
    grid.columns = std::max(int(std::ceil(widthM / grid.cellM - 1e-9)), 1);
    grid.rows = std::max(int(std::ceil(heightM / grid.cellM - 1e-9)), 1);
    grid.cmPerPixel.assign(std::size_t(grid.columns) * std::size_t(grid.rows), kMissed);
    return grid;
}

void addView(CoverageGrid &grid, const CameraView &view, std::span<const GroundPoint> footprint)
{
    Bounds bounds;
    for (const GroundPoint &corner : footprint)
        bounds.include(corner);
    // Limits the numbers before they become integers.
    const auto cellIndex = [&grid](double offsetM, int count) {
        return int(std::clamp(std::floor(offsetM / grid.cellM), -1.0, double(count)));
    };
    const int firstColumn = std::max(cellIndex(bounds.west - grid.northWest.eastM, grid.columns), 0);
    const int lastColumn = std::min(cellIndex(bounds.east - grid.northWest.eastM, grid.columns), grid.columns - 1);
    const int firstRow = std::max(cellIndex(grid.northWest.northM - bounds.north, grid.rows), 0);
    const int lastRow = std::min(cellIndex(grid.northWest.northM - bounds.south, grid.rows), grid.rows - 1);

    for (int row = firstRow; row <= lastRow; ++row) {
        for (int column = firstColumn; column <= lastColumn; ++column) {
            float &best = grid.cmPerPixel[std::size_t(row) * std::size_t(grid.columns) + std::size_t(column)];
            if (std::isnan(best))
                continue;
            if (const auto look = lookAt(view, grid.centerOf(column, row)))
                best = std::min(best, float(look->cmPerPixel));
        }
    }
}

} // namespace

GroundPoint CoverageGrid::centerOf(int column, int row) const
{
    return {.eastM = northWest.eastM + (column + 0.5) * cellM, .northM = northWest.northM - (row + 0.5) * cellM};
}

CoverageGrid coverageOf(std::span<const CameraView> views, std::span<const GroundPoint> site)
{
    std::vector<std::vector<GroundPoint>> footprints;
    footprints.reserve(views.size());
    for (const CameraView &view : views)
        footprints.push_back(footprintOf(view));

    Bounds bounds;
    const bool hasSite = site.size() >= 3;
    if (hasSite) {
        std::ranges::for_each(site, [&bounds](const GroundPoint &corner) { bounds.include(corner); });
    } else {
        for (const auto &footprint : footprints)
            std::ranges::for_each(footprint, [&bounds](const GroundPoint &corner) { bounds.include(corner); });
    }

    CoverageGrid grid = emptyGrid(bounds);
    if (hasSite) {
        for (int row = 0; row < grid.rows; ++row) {
            for (int column = 0; column < grid.columns; ++column) {
                if (!contains(site, grid.centerOf(column, row)))
                    grid.cmPerPixel[std::size_t(row) * std::size_t(grid.columns) + std::size_t(column)] = kOutside;
            }
        }
    }
    for (std::size_t i = 0; i < views.size(); ++i)
        addView(grid, views[i], footprints[i]);
    return grid;
}

CoverageSummary summaryOf(const CoverageGrid &grid, double requiredCmPerPixel)
{
    CoverageSummary summary;
    const double cellM2 = grid.cellM * grid.cellM;
    const std::size_t columns = std::size_t(grid.columns);
    std::vector<bool> open(grid.cmPerPixel.size()); // part of a gap that is not counted yet
    for (std::size_t i = 0; i < grid.cmPerPixel.size(); ++i) {
        const float cm = grid.cmPerPixel[i];
        if (std::isnan(cm))
            continue;
        const bool detailed = cm <= requiredCmPerPixel;
        (detailed ? summary.detailedM2 : std::isinf(cm) ? summary.missedM2 : summary.coarseM2) += cellM2;
        open[i] = !detailed;
    }

    std::vector<std::size_t> cells;
    for (std::size_t start = 0; start < open.size(); ++start) {
        if (!open[start])
            continue;
        cells.assign(1, start);
        open[start] = false;
        const auto visit = [&](std::size_t cell) {
            if (open[cell]) {
                open[cell] = false;
                cells.push_back(cell);
            }
        };
        GroundPoint sum;
        for (std::size_t next = 0; next < cells.size(); ++next) {
            const std::size_t cell = cells[next];
            const std::size_t column = cell % columns;
            if (column > 0)
                visit(cell - 1);
            if (column + 1 < columns)
                visit(cell + 1);
            if (cell >= columns)
                visit(cell - columns);
            if (cell + columns < open.size())
                visit(cell + columns);
            const GroundPoint center = grid.centerOf(int(column), int(cell / columns));
            sum.eastM += center.eastM;
            sum.northM += center.northM;
        }
        if (cells.size() < kMinGapCells)
            continue;

        // The middle of a curved gap may lie outside it, so take the nearest cell.
        const double count = double(cells.size());
        CoverageGap gap{.areaM2 = count * cellM2};
        double nearestM = std::numeric_limits<double>::infinity();
        for (const std::size_t cell : cells) {
            const GroundPoint center = grid.centerOf(int(cell % columns), int(cell / columns));
            const double distanceM = std::hypot(center.eastM - sum.eastM / count, center.northM - sum.northM / count);
            if (distanceM < nearestM) {
                nearestM = distanceM;
                gap.center = center;
            }
        }
        summary.gaps.push_back(gap);
    }
    std::ranges::stable_sort(summary.gaps, std::ranges::greater{}, &CoverageGap::areaM2);
    return summary;
}

} // namespace groundseen
