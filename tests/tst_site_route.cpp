// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/geo.h"
#include "coverage/coverage_grid.h"
#include "coverage/site_route.h"

#include <QTest>

#include <cmath>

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
    const double frameM = 2 * 50 * std::tan(25 * 3.14159265 / 180);
    const std::vector<GroundPoint> route = routeOver(area, frameM * 0.8);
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
    const CoverageSummary summary = summaryOf(coverageOf(views, area), 2);
    QCOMPARE(summary.gaps.size(), 0U);
    QVERIFY(summary.detailedM2 > 0.99 * summary.areaM2());
}

QTEST_APPLESS_MAIN(TestSiteRoute)
#include "tst_site_route.moc"
