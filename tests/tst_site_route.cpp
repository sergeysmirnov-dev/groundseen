// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/geo.h"
#include "coverage/coverage_grid.h"
#include "coverage/site_route.h"

#include <QTest>

#include <cmath>
#include <limits>

using namespace groundseen;

namespace {

double lengthM(const GroundPoint &a, const GroundPoint &b)
{
    return std::hypot(a.eastM - b.eastM, a.northM - b.northM);
}

// Straight down from 50 m. The wide side of the frame lies across the flight.
CameraView viewAt(const GroundPoint &position, double headingDeg)
{
    return {.position = position,
            .heightAboveHomeM = 50,
            .axes = axesOf(headingDeg, -90, 0),
            .focalPx = focalPxOf(50, 3840),
            .halfWidthPx = 1920,
            .halfHeightPx = 1080};
}

const double kFrameM = 2 * 50 * std::tan(25 * 3.14159265 / 180);

// What the camera sees on the way.
std::vector<CameraView> flown(const std::vector<GroundPoint> &route)
{
    std::vector<CameraView> views;
    for (std::size_t i = 1; i < route.size(); ++i) {
        const GroundPoint &from = route[i - 1];
        const GroundPoint &to = route[i];
        const double headingDeg = std::atan2(to.eastM - from.eastM, to.northM - from.northM) * 180 / 3.14159265;
        const int steps = int(lengthM(from, to)) + 1;
        for (int step = 0; step <= steps; ++step) {
            const double share = double(step) / steps;
            views.push_back(viewAt({std::lerp(from.eastM, to.eastM, share), std::lerp(from.northM, to.northM, share)},
                                   headingDeg));
        }
    }
    return views;
}

// 200 x 200 m that were filmed everywhere except the given places.
template <typename IsGap>
CoverageGrid gridWithGaps(IsGap isGap)
{
    CoverageGrid grid{.northWest = {0, 200}, .cellM = 1, .columns = 200, .rows = 200};
    for (int row = 0; row < grid.rows; ++row) {
        for (int column = 0; column < grid.columns; ++column)
            grid.cmPerPixel.push_back(isGap(grid.centerOf(column, row)) ? std::numeric_limits<float>::infinity() : 2);
    }
    return grid;
}

std::vector<GroundPoint> gapRoute(const CoverageGrid &grid, const std::vector<CoverageGap> &gaps, double stripM,
                                  const GroundPoint &start)
{
    return routeOver(grid, gaps, stripM, start, 250).value_or(std::vector<GroundPoint>());
}

} // namespace

class TestSiteRoute : public QObject
{
    Q_OBJECT

private slots:
    void stripsGoThereAndBack();
    void stripsFollowTheLongestSide();
    void narrowAreaNeedsOneStrip();
    void impossibleAreasGiveNothing();
    void flownRouteLeavesNoGaps();
    void narrowGapNeedsOneStrip();
    void nearestGapIsNext();
    void smallGapUnderAStripAddsNothing();
    void frameAroundTheSiteIsNotCrossed();
    void gapsAreClosedByTheirRoute();
    void stripsMayBeNarrowerThanCells();
    void tooManyStripsAreNotCalculated();
};

void TestSiteRoute::stripsGoThereAndBack()
{
    const std::vector<GroundPoint> area{{0, 0}, {200, 0}, {200, 90}, {0, 90}};
    const std::vector<GroundPoint> route = routeOver(area, 30);
    QCOMPARE(route.size(), 6U);
    for (std::size_t i = 0; i < route.size(); i += 2) {
        QVERIFY(std::abs(lengthM(route[i], route[i + 1]) - 200) < 0.01);
        QVERIFY(std::abs(route[i].northM - route[i + 1].northM) < 0.01);
    }
    // The end of a strip is next to the beginning of the following one.
    QVERIFY(std::abs(lengthM(route[1], route[2]) - 30) < 0.01);
    QVERIFY(std::abs(lengthM(route[3], route[4]) - 30) < 0.01);
}

void TestSiteRoute::stripsFollowTheLongestSide()
{
    const std::vector<GroundPoint> area{{0, 0}, {30, 30}, {-70, 130}, {-100, 100}};
    const std::vector<GroundPoint> route = routeOver(area, 25);
    QCOMPARE(route.size(), 4U);
    const GroundPoint strip{route[1].eastM - route[0].eastM, route[1].northM - route[0].northM};
    QVERIFY(std::abs(strip.eastM + strip.northM) < 0.01); // to the north-west or back
}

void TestSiteRoute::narrowAreaNeedsOneStrip()
{
    const std::vector<GroundPoint> area{{0, 0}, {200, 0}, {200, 10}, {0, 10}};
    const std::vector<GroundPoint> route = routeOver(area, 30);
    QCOMPARE(route.size(), 2U);
    QVERIFY(std::abs(route[0].northM - 5) < 0.01);
}

void TestSiteRoute::impossibleAreasGiveNothing()
{
    const std::vector<GroundPoint> line{{0, 0}, {200, 0}};
    QVERIFY(routeOver(line, 30).empty());
    const std::vector<GroundPoint> point{{5, 5}, {5, 5}, {5, 5}};
    QVERIFY(routeOver(point, 30).empty());
    const std::vector<GroundPoint> area{{0, 0}, {200, 0}, {200, 90}};
    QVERIFY(routeOver(area, 0).empty());
}

void TestSiteRoute::flownRouteLeavesNoGaps()
{
    // Not a rectangle, and one corner points inwards.
    const std::vector<GroundPoint> area{{0, 0}, {220, 20}, {180, 80}, {200, 150}, {20, 130}};
    const CoverageSummary summary = summaryOf(coverageOf(flown(routeOver(area, kFrameM * 0.8)), area), 2);
    QCOMPARE(summary.gaps.size(), 0U);
    QVERIFY(summary.detailedM2 > 0.99 * summary.areaM2());
}

void TestSiteRoute::narrowGapNeedsOneStrip()
{
    // Across the site and at an angle to its sides.
    const CoverageGrid grid = gridWithGaps([](const GroundPoint &place) {
        return std::abs(place.northM - place.eastM / 2 - 50) < 8 && place.eastM > 50 && place.eastM < 150;
    });
    const std::vector<GroundPoint> route = gapRoute(grid, summaryOf(grid, 5).gaps, 30, {0, 0});
    QCOMPARE(route.size(), 2U);
    QVERIFY(std::abs(lengthM(route[0], route[1]) - 115) < 8);
    QVERIFY(std::abs(route[0].northM - route[0].eastM / 2 - 50) < 8);
    QVERIFY(std::abs(route[1].northM - route[1].eastM / 2 - 50) < 8);
}

void TestSiteRoute::nearestGapIsNext()
{
    // The largest gap is in the middle, the smallest is at the start.
    const CoverageGrid grid = gridWithGaps([](const GroundPoint &place) {
        const bool inRow = place.northM > 90 && place.northM < 110;
        return inRow && (place.eastM < 10 || std::abs(place.eastM - 100) < 25 || place.eastM > 180);
    });
    const std::vector<GroundPoint> route = gapRoute(grid, summaryOf(grid, 5).gaps, 30, {0, 0});
    QCOMPARE(route.size(), 6U);
    QVERIFY(route[1].eastM < 20);
    QVERIFY(route[2].eastM < route[3].eastM); // flown away from the start
    QVERIFY(std::abs(route[2].eastM - 75) < 2);
    QVERIFY(std::abs(route[3].eastM - 125) < 2);
    QVERIFY(route[4].eastM > 170);

    const std::vector<GroundPoint> back = gapRoute(grid, summaryOf(grid, 5).gaps, 30, {200, 100});
    QCOMPARE(back.size(), 6U);
    QVERIFY(back[0].eastM > 170);
    QVERIFY(back[5].eastM < 20);
}

void TestSiteRoute::smallGapUnderAStripAddsNothing()
{
    const CoverageGrid grid = gridWithGaps([](const GroundPoint &place) {
        const bool large = std::abs(place.northM - 100) < 5 && place.eastM > 20 && place.eastM < 180;
        const bool small = std::abs(place.northM - 110) < 2 && std::abs(place.eastM - 100) < 5;
        return large || small;
    });
    const CoverageSummary summary = summaryOf(grid, 5);
    QCOMPARE(summary.gaps.size(), 2U);
    QCOMPARE(gapRoute(grid, summary.gaps, 30, {0, 0}).size(), 2U);
    QCOMPARE(gapRoute(grid, summary.gaps, 15, {0, 0}).size(), 4U);
}

void TestSiteRoute::frameAroundTheSiteIsNotCrossed()
{
    // Only the edge of the site is missing: one gap in the form of a ring.
    const CoverageGrid grid = gridWithGaps([](const GroundPoint &place) {
        return std::max(std::abs(place.eastM - 100), std::abs(place.northM - 100)) > 90;
    });
    const CoverageSummary summary = summaryOf(grid, 5);
    QCOMPARE(summary.gaps.size(), 1U);
    const std::vector<GroundPoint> route = gapRoute(grid, summary.gaps, 30, {0, 0});
    double wholeM = 0;
    for (std::size_t i = 1; i < route.size(); ++i)
        wholeM += lengthM(route[i - 1], route[i]);
    // Around the site it is 760 m, over the whole site 1600 m.
    QVERIFY(wholeM < 1000);
}

void TestSiteRoute::gapsAreClosedByTheirRoute()
{
    const std::vector<GroundPoint> area{{0, 0}, {220, 20}, {180, 80}, {200, 150}, {20, 130}};
    std::vector<CameraView> views = flown(routeOver(area, kFrameM * 0.8));
    // Two pieces of the flight without a picture.
    std::erase_if(views, [](const CameraView &view) {
        const GroundPoint &place = view.position;
        return lengthM(place, {60, 40}) < 35 || lengthM(place, {150, 100}) < 25;
    });
    const CoverageGrid before = coverageOf(views, area);
    const CoverageSummary missed = summaryOf(before, 2);
    QVERIFY(missed.gaps.size() >= 2);

    const std::vector<GroundPoint> route = gapRoute(before, missed.gaps, kFrameM * 0.8, {0, 0});
    const std::vector<CameraView> again = flown(route);
    views.insert(views.end(), again.begin(), again.end());
    QCOMPARE(summaryOf(coverageOf(views, area), 2).gaps.size(), 0U);
    // Much shorter than the first flight.
    QVERIFY(again.size() < 0.6 * double(views.size() - again.size()));
}

void TestSiteRoute::stripsMayBeNarrowerThanCells()
{
    CoverageGrid grid = gridWithGaps([](const GroundPoint &place) {
        return std::abs(place.northM - 100) < 5 && place.eastM > 50 && place.eastM < 150;
    });
    // The same cells, but ten metres large: a gap of 1000 x 100 m.
    grid.cellM = 10;
    grid.northWest = {0, 2000};
    for (const double stripM : {3.0, 5.0, 9.0}) {
        const std::vector<GroundPoint> route = gapRoute(grid, summaryOf(grid, 5).gaps, stripM, {0, 0});
        QCOMPARE(route.size(), 2 * std::size_t(std::ceil(100 / stripM)));
        for (std::size_t i = 0; i < route.size(); i += 2)
            QVERIFY(std::abs(lengthM(route[i], route[i + 1]) - 1000) < 0.01);
    }
}

void TestSiteRoute::tooManyStripsAreNotCalculated()
{
    const CoverageGrid grid = gridWithGaps([](const GroundPoint &) { return true; });
    const std::vector<CoverageGap> gaps = summaryOf(grid, 5).gaps;
    QCOMPARE(routeOver(grid, gaps, 20, {0, 0}, 10)->size(), 20U);
    QVERIFY(!routeOver(grid, gaps, 20, {0, 0}, 9));
    QVERIFY(!routeOver(grid, gaps, 1e-12, {0, 0}, 250));

    // Many small gaps, one strip for each.
    const CoverageGrid spots = gridWithGaps([](const GroundPoint &place) {
        return std::fmod(place.eastM, 20) < 3 && std::fmod(place.northM, 20) < 3;
    });
    QVERIFY(routeOver(spots, summaryOf(spots, 5).gaps, 5, {0, 0}, 100));
    QVERIFY(!routeOver(spots, summaryOf(spots, 5).gaps, 5, {0, 0}, 99));
}

QTEST_APPLESS_MAIN(TestSiteRoute)
#include "tst_site_route.moc"
