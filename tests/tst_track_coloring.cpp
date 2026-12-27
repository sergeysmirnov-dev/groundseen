// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "analysis/track_coloring.h"

#include <QTest>

#include <cmath>
#include <functional>

using namespace groundseen;

namespace {

constexpr std::int64_t kSecondUs = 1'000'000;

// One point a second, with the altitude and speed given for every second.
VehicleData flight(int durationS, const std::function<double(int)> &valueAt)
{
    VehicleData vehicle;
    for (int second = 0; second <= durationS; ++second) {
        const std::int64_t timestampUs = second * kSecondUs;
        vehicle.positions.append({timestampUs, 47 + second * 1e-5, 8});
        vehicle.motion.append({.timestampUs = timestampUs,
                               .altitudeAboveHomeM = valueAt(second),
                               .groundSpeedMps = valueAt(second)});
    }
    return vehicle;
}

} // namespace

class TestTrackColoring : public QObject
{
    Q_OBJECT

private slots:
    void boundsAreRound_data();
    void boundsAreRound();
    void piecesFollowTheValue();
    void lostLinkIsUnknown();
    void gpsErrorHasFixedSteps();
    void longFlightKeepsTheHighestValue();
    void unknownValueIsNotHidden();
    void emptyFlight();
};

void TestTrackColoring::boundsAreRound_data()
{
    QTest::addColumn<double>("lowest");
    QTest::addColumn<double>("highest");
    QTest::addColumn<std::vector<double>>("bounds");

    QTest::newRow("height") << 0.0 << 125.0 << std::vector<double>{0, 25, 50, 75, 100, 125};
    QTest::newRow("just above") << 0.0 << 125.1 << std::vector<double>{0, 50, 100, 150};
    QTest::newRow("slow") << 0.0 << 3.1 << std::vector<double>{0, 1, 2, 3, 4};
    QTest::newRow("below home") << -12.0 << 30.0 << std::vector<double>{-20, -10, 0, 10, 20, 30};
    QTest::newRow("constant") << 50.0 << 50.0 << std::vector<double>{50, 51};
    QTest::newRow("mountain") << 0.0 << 4800.0 << std::vector<double>{0, 1000, 2000, 3000, 4000, 5000};
}

void TestTrackColoring::boundsAreRound()
{
    QFETCH(double, lowest);
    QFETCH(double, highest);
    const VehicleData vehicle = flight(10, [=](int second) { return second < 5 ? lowest : highest; });
    QTEST(trackColoringOf(vehicle, TrackValue::Altitude).bounds, "bounds");
}

void TestTrackColoring::piecesFollowTheValue()
{
    const VehicleData vehicle = flight(30, [](int second) { return second <= 10 ? 1 : second <= 20 ? 100 : 40; });
    const TrackColoring coloring = trackColoringOf(vehicle, TrackValue::Speed);
    QCOMPARE(coloring.bounds, (std::vector<double>{0, 20, 40, 60, 80, 100}));
    QCOMPARE(coloring.pieces.size(), 3u);
    QCOMPARE(coloring.pieces[0].firstPoint, 0u);
    QCOMPARE(coloring.pieces[0].lastPoint, 10u);
    QCOMPARE(coloring.pieces[0].step, 0);
    QCOMPARE(coloring.pieces[1].firstPoint, 10u); // no break in the track
    QCOMPARE(coloring.pieces[1].lastPoint, 20u);
    QCOMPARE(coloring.pieces[1].step, 4); // 100 is the last bound
    QCOMPARE(coloring.pieces[2].lastPoint, 30u);
    QCOMPARE(coloring.pieces[2].step, 2); // 40 belongs to the upper step
}

void TestTrackColoring::lostLinkIsUnknown()
{
    VehicleData vehicle = flight(10, [](int) { return 50; });
    vehicle.positions.append({20 * kSecondUs, 47.001, 8});
    vehicle.motion.append({.timestampUs = 20 * kSecondUs, .altitudeAboveHomeM = 50});
    vehicle.positions.append({21 * kSecondUs, 47.002, 8});
    const TrackColoring coloring = trackColoringOf(vehicle, TrackValue::Altitude);
    QCOMPARE(coloring.pieces.size(), 3u);
    QCOMPARE(coloring.pieces[1].step, -1);
    QCOMPARE(coloring.pieces[1].firstPoint, 10u);
    QCOMPARE(coloring.pieces[1].lastPoint, 11u);
    QCOMPARE(coloring.pieces[2].step, 0);
}

void TestTrackColoring::gpsErrorHasFixedSteps()
{
    VehicleData vehicle = flight(40, [](int) { return 0; });
    for (int second = 0; second <= 40; ++second) {
        GpsSample sample{.timestampUs = second * kSecondUs, .hasFix = second < 30, .horizontalErrorM = 0.8};
        if (second > 10)
            sample.horizontalErrorM = 3;
        if (second > 20)
            sample.horizontalErrorM = 50;
        vehicle.gps.append(sample);
    }
    const TrackColoring coloring = trackColoringOf(vehicle, TrackValue::GpsError);
    QCOMPARE(coloring.bounds.size(), 6u);
    QVERIFY(std::isinf(coloring.bounds.back()));
    std::vector<int> steps;
    for (const TrackPiece &piece : coloring.pieces)
        steps.push_back(piece.step);
    QCOMPARE(steps, (std::vector<int>{0, 2, 4, -1})); // without a fix the error means nothing
}

void TestTrackColoring::longFlightKeepsTheHighestValue()
{
    // Climbs over 100 m for a single second.
    const VehicleData vehicle = flight(10'000, [](int second) { return second == 5'003 ? 110 : second % 2; });
    const TrackColoring coloring = trackColoringOf(vehicle, TrackValue::Altitude, 100);
    QVERIFY(coloring.pieces.size() <= 100);
    QCOMPARE(coloring.pieces.back().lastPoint, 10'000u);
    int high = 0;
    for (const TrackPiece &piece : coloring.pieces)
        high += piece.step == int(coloring.bounds.size()) - 2;
    QCOMPARE(high, 1);
}

void TestTrackColoring::unknownValueIsNotHidden()
{
    VehicleData vehicle = flight(1'000, [](int) { return 0; });
    for (int second = 0; second <= 1'000; ++second)
        vehicle.gps.append({.timestampUs = second * kSecondUs, .hasFix = second != 500, .horizontalErrorM = 0.5});
    const TrackColoring coloring = trackColoringOf(vehicle, TrackValue::GpsError, 10);
    QCOMPARE(coloring.pieces.size(), 3u);
    QCOMPARE(coloring.pieces[1].step, -1);
}

void TestTrackColoring::emptyFlight()
{
    QVERIFY(trackColoringOf({}, TrackValue::Altitude).pieces.empty());
    VehicleData vehicle;
    vehicle.positions.append({0, 47, 8});
    QVERIFY(trackColoringOf(vehicle, TrackValue::Altitude).pieces.empty());

    // Positions without any other data are still a track.
    vehicle.positions.append({kSecondUs, 47.001, 8});
    const TrackColoring coloring = trackColoringOf(vehicle, TrackValue::Altitude);
    QCOMPARE(coloring.pieces.size(), 1u);
    QCOMPARE(coloring.pieces[0].step, -1);
    QVERIFY(coloring.bounds.empty());
}

QTEST_GUILESS_MAIN(TestTrackColoring)
#include "tst_track_coloring.moc"
