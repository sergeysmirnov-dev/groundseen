// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "analysis/route_clearance.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

constexpr GeoPoint kHome{44.8, 20.4};

GeoPoint at(double eastM, double northM)
{
    return LocalFrame(kHome).toGeo({eastM, northM});
}

// A hill of the given height 500 m north of home, flat ground around it.
Ground hill(float heightM)
{
    std::vector<float> heights(21 * 21, 0.0F);
    heights[15 * 21 + 10] = heightM;
    return Ground({-1000, -1000}, 100, 21, heights);
}

bool near(double value, double expected)
{
    return std::abs(value - expected) < 0.5;
}

} // namespace

class TestRouteClearance : public QObject
{
    Q_OBJECT

private slots:
    void emptyRouteHasNoHeights();
    void flatGroundKeepsTheHeights();
    void hillBetweenPointsIsFound();
    void valleyBetweenPointsIsFound();
    void heightsStartAtTheTakeoffPoint();
    void wayToTheFirstPointCounts();
};

void TestRouteClearance::emptyRouteHasNoHeights()
{
    QVERIFY(!clearanceOf({}, {}, LocalFrame(kHome), hill(50)));
}

void TestRouteClearance::flatGroundKeepsTheHeights()
{
    const auto result =
        clearanceOf({.points = {{at(0, 0), 40}, {at(0, 300), 60}}}, {}, LocalFrame(kHome), hill(0));
    QVERIFY(result.has_value());
    QCOMPARE(result->pointsM.size(), 2U);
    QVERIFY(near(result->pointsM[1], 60));
    QVERIFY(near(result->lowest.heightM, 40));
    QVERIFY(near(result->highest.heightM, 60));
}

void TestRouteClearance::hillBetweenPointsIsFound()
{
    // Both ends are over flat ground.
    const auto result = clearanceOf({.points = {{at(0, 0), 40}, {at(0, 200), 40}, {at(0, 800), 40}}}, {},
                                    LocalFrame(kHome), hill(30));
    QVERIFY(near(result->lowest.heightM, 10));
    QCOMPARE(result->lowest.toPoint, 2);
    QVERIFY(near(result->pointsM[2], 40));
}

void TestRouteClearance::valleyBetweenPointsIsFound()
{
    const auto result =
        clearanceOf({.points = {{at(0, 0), 40}, {at(0, 800), 40}}}, {}, LocalFrame(kHome), hill(-90));
    QVERIFY(near(result->highest.heightM, 130));
    QCOMPARE(result->highest.toPoint, 1);
    QVERIFY(near(result->lowest.heightM, 40));
}

void TestRouteClearance::heightsStartAtTheTakeoffPoint()
{
    // The drone takes off on the hill, so everything else is lower.
    const auto result = clearanceOf({.points = {{at(0, 0), 40}}}, at(0, 500), LocalFrame(kHome), hill(30));
    QVERIFY(near(result->pointsM[0], 70));
    QVERIFY(near(result->lowest.heightM, 40));
}

void TestRouteClearance::wayToTheFirstPointCounts()
{
    const Route route{.points = {{at(0, 800), 40}}};
    QVERIFY(near(clearanceOf(route, {}, LocalFrame(kHome), hill(30))->lowest.heightM, 40));
    QVERIFY(near(clearanceOf(route, at(0, 0), LocalFrame(kHome), hill(30))->lowest.heightM, 10));
}

QTEST_APPLESS_MAIN(TestRouteClearance)
#include "tst_route_clearance.moc"
