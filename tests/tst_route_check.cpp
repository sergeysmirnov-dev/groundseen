// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "analysis/route_check.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

constexpr std::int64_t kSecondUs = 1'000'000;
constexpr GeoPoint kHome{44.8, 20.4};

struct Flown {
    double eastM = 0;
    double northM = 0;
    double heightM = 40;
};

GeoPoint at(double eastM, double northM)
{
    return LocalFrame(kHome).toGeo({eastM, northM});
}

// One position a second.
VehicleData flightThrough(const std::vector<Flown> &places)
{
    VehicleData vehicle;
    std::int64_t timestampUs = 0;
    for (const Flown &place : places) {
        const GeoPoint point = at(place.eastM, place.northM);
        vehicle.positions.append({timestampUs, point.latitudeDeg, point.longitudeDeg});
        vehicle.motion.append({.timestampUs = timestampUs, .altitudeAboveHomeM = place.heightM});
        timestampUs += kSecondUs;
    }
    return vehicle;
}

// North, then east.
const Route kRoute{.points = {{at(0, 0), 40}, {at(0, 100), 40}, {at(100, 100), 40}}};

} // namespace

class TestRouteCheck : public QObject
{
    Q_OBJECT

private slots:
    void flownRouteIsReached();
    void pointBetweenTwoPositionsIsReached();
    void missedPointIsMeasured();
    void firstVisitCounts();
    void standingOnTheGroundIsNoFlight();
    void silenceIsNoFlight();
    void smallErrorIsNoBigDeviation();
    void detourIsFound();
    void wayToTheRouteIsNoDeviation();
    void leavingTheFenceIsFound();
    void flightInsideTheFenceHasNoExits();
    void exitAtTheEndIsFound();
};

void TestRouteCheck::flownRouteIsReached()
{
    const RouteCheck check =
        checkRoute(flightThrough({{0, 0}, {0, 50}, {0, 99, 38}, {50, 100}, {100, 101}}), kRoute);
    QCOMPARE(check.points.size(), 3U);
    for (const RoutePointCheck &point : check.points)
        QVERIFY(point.reached);
    QCOMPARE(check.points[1].timestampUs / kSecondUs, 2);
    QVERIFY(std::abs(check.points[1].heightM - 38) < 0.1);
}

void TestRouteCheck::pointBetweenTwoPositionsIsReached()
{
    // A fast drone reports a position only every 30 metres.
    const RouteCheck check = checkRoute(flightThrough({{0, 85, 30}, {0, 115, 50}}), kRoute);
    QVERIFY(check.points[1].reached);
    QVERIFY(check.points[1].distanceM < 0.1);
    QVERIFY(std::abs(check.points[1].heightM - 40) < 0.1);
    QVERIFY(std::abs(double(check.points[1].timestampUs) - 0.5 * kSecondUs) < 1'000);
}

void TestRouteCheck::missedPointIsMeasured()
{
    const RouteCheck check = checkRoute(flightThrough({{0, 0}, {0, 40}, {0, 80}, {30, 80}}), kRoute);
    QVERIFY(check.points[0].reached);
    QVERIFY(!check.points[1].reached);
    QVERIFY(std::abs(check.points[1].distanceM - 20) < 0.1);
    QVERIFY(!check.points[2].reached);
    QVERIFY(!check.farthest); // only one point was reached
}

void TestRouteCheck::firstVisitCounts()
{
    const RouteCheck check = checkRoute(flightThrough({{3, 0}, {3, 50}, {0, 50}, {0, 0}}), kRoute);
    QVERIFY(check.points[0].reached);
    QCOMPARE(check.points[0].timestampUs, 0);
    QVERIFY(std::abs(check.points[0].distanceM - 3) < 0.1);
}

void TestRouteCheck::standingOnTheGroundIsNoFlight()
{
    const RouteCheck check = checkRoute(flightThrough({{0, 0, 0}, {0, 100, 0.2}}), kRoute);
    QVERIFY(check.points.empty());
    QVERIFY(!check.farthest);
}

void TestRouteCheck::silenceIsNoFlight()
{
    VehicleData vehicle = flightThrough({{0, 50}});
    const GeoPoint later = at(0, 150);
    vehicle.positions.append({20 * kSecondUs, later.latitudeDeg, later.longitudeDeg});
    QVERIFY(!checkRoute(vehicle, kRoute).points[1].reached);
}

void TestRouteCheck::smallErrorIsNoBigDeviation()
{
    const RouteCheck check = checkRoute(flightThrough({{0, 0}, {2, 50}, {0, 100}, {50, 98}, {100, 100}}), kRoute);
    QVERIFY(check.farthest.has_value());
    QVERIFY(std::abs(check.farthest->distanceM - 2) < 0.1);
}

void TestRouteCheck::detourIsFound()
{
    const RouteCheck check = checkRoute(flightThrough({{0, 0}, {-25, 50}, {0, 100}, {50, 98}, {100, 100}}), kRoute);
    QVERIFY(check.farthest.has_value());
    QVERIFY(std::abs(check.farthest->distanceM - 25) < 0.1);
    QCOMPARE(check.farthest->timestampUs, kSecondUs);
}

void TestRouteCheck::wayToTheRouteIsNoDeviation()
{
    const RouteCheck check =
        checkRoute(flightThrough({{-200, 0}, {0, 0}, {0, 100}, {100, 100}, {300, 300}}), kRoute);
    QVERIFY(check.farthest.has_value());
    QVERIFY(check.farthest->distanceM < 0.1);
}

void TestRouteCheck::leavingTheFenceIsFound()
{
    const std::vector<GeoPoint> fence{at(-50, -50), at(50, -50), at(50, 50), at(-50, 50)};
    const auto exits =
        fenceExits(flightThrough({{0, 0}, {60, 0}, {70, 0}, {40, 0}, {0, 0}, {0, -60}, {0, 0}}), fence);
    QCOMPARE(exits.size(), 2U);
    QCOMPARE(exits[0], (TimeRange{1 * kSecondUs, 3 * kSecondUs}));
    QCOMPARE(exits[1], (TimeRange{5 * kSecondUs, 6 * kSecondUs}));
}

void TestRouteCheck::flightInsideTheFenceHasNoExits()
{
    const std::vector<GeoPoint> fence{at(-50, -50), at(50, -50), at(50, 50), at(-50, 50)};
    QVERIFY(fenceExits(flightThrough({{0, 0}, {40, 0}, {0, -40}}), fence).empty());
    QVERIFY(fenceExits(flightThrough({{0, 0}, {400, 0}}), {}).empty());
}

void TestRouteCheck::exitAtTheEndIsFound()
{
    const std::vector<GeoPoint> fence{at(-50, -50), at(50, -50), at(50, 50), at(-50, 50)};
    const auto exits = fenceExits(flightThrough({{0, 0}, {60, 0}, {70, 0}}), fence);
    QCOMPARE(exits.size(), 1U);
    QCOMPARE(exits[0], (TimeRange{1 * kSecondUs, 2 * kSecondUs}));
}

QTEST_APPLESS_MAIN(TestRouteCheck)
#include "tst_route_check.moc"
