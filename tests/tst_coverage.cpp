// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/camera_angles.h"
#include "coverage/camera_track.h"
#include "coverage/coverage_grid.h"
#include "coverage/place_history.h"

#include <QTest>

#include <cmath>
#include <vector>

using namespace groundseen;

namespace {

constexpr std::int64_t kSecondUs = 1'000'000;
constexpr GeoPoint kHome{47.0, 8.0};

bool near(double value, double expected, double tolerance)
{
    return std::abs(value - expected) <= tolerance;
}

// Looks straight down from 50 m: a frame covers 46.6 x 26.2 m with 1.21 cm per pixel.
CameraView viewFrom(GroundPoint position, std::int64_t timestampUs = 0, double pitchDeg = -90,
                    double headingDeg = 0)
{
    return {
        .timestampUs = timestampUs,
        .position = position,
        .heightAboveHomeM = 50,
        .axes = axesOf(headingDeg, pitchDeg, 0),
        .focalPx = focalPxOf(50, 3840),
        .halfWidthPx = 1920,
        .halfHeightPx = 1080,
    };
}

std::vector<GroundPoint> rectangle(double west, double south, double east, double north)
{
    return {{west, south}, {east, south}, {east, north}, {west, north}};
}

// Flies north at 10 m/s and 50 m, with samples once a second.
VehicleData straightFlight(int durationS)
{
    const LocalFrame frame(kHome);
    VehicleData vehicle;
    for (int second = 0; second <= durationS; ++second) {
        const std::int64_t timestampUs = second * kSecondUs;
        const GeoPoint place = frame.toGeo({0, second * 10.0});
        vehicle.positions.append({timestampUs, place.latitudeDeg, place.longitudeDeg});
        vehicle.motion.append({.timestampUs = timestampUs, .altitudeAboveHomeM = 50});
        vehicle.attitudes.append({.timestampUs = timestampUs, .rollDeg = 10, .headingDeg = 0});
        vehicle.gps.append({.timestampUs = timestampUs, .hasFix = true});
    }
    return vehicle;
}

PlaceHistory historyIn(const CameraTrack &track, const GroundPoint &place, double requiredCmPerPixel)
{
    return historyOf(std::span(&track, 1), place, requiredCmPerPixel);
}

} // namespace

class TestCoverage : public QObject
{
    Q_OBJECT

private slots:
    void trackNeedsCameraAngle();
    void positionIsFoundBetweenSamples();
    void newestPositionStaysForAMoment();
    void gimbalYawAddsToHeading();
    void servoCameraIsMeasuredFromTheHorizon_data();
    void servoCameraIsMeasuredFromTheHorizon();
    void slowLeanIsNoticedToo();
    void levelCameraIgnoresTheLean();
    void fixedCameraTiltsWithTheDrone();
    void zoomComesFromTheLog();
    void zoomWithoutAnAngleIsNoticed();
    void timeWithoutSatellitesIsSeparate();
    void dataGapIsNotFilledIn();
    void droneOnTheGroundFilmsNothing();
    void photosReplaceTheFlight();
    void photoWithoutAngleIsCounted();
    void everyPhotoIsAMoment();
    void onlyRecordedTimeCounts();
    void siteIsSplitIntoThreeParts();
    void siteCanHaveAnyShape();
    void gapsAreFoundAndSorted();
    void centerOfACurvedGapIsInside();
    void withoutSiteTheGridTakesEverythingFilmed();
    void lowerGroundIsCoveredWider();
    void emptyDataGivesEmptyGrid();
    void placeHasOneMomentPerPass();
    void finestMomentComesFirst();
    void clearlyFinerFrameWinsOverSteeperOne();
    void directionsNeedTheRequiredDetail();
    void flightsShareTheirHistory();
    void addedFlightKeepsItsOwnTakeoffPoint();
};

void TestCoverage::trackNeedsCameraAngle()
{
    const VehicleData vehicle = straightFlight(10);
    const CameraTrack unknown = cameraTrackOf(vehicle, {});
    QVERIFY(unknown.views.empty());
    QVERIFY(near(unknown.withoutAngleS, 10, 0.3));

    const CameraTrack confirmed = cameraTrackOf(vehicle, {.mount = CameraMount::StraightDown});
    QCOMPARE(confirmed.views.size(), 51u);
    QCOMPARE(confirmed.withoutAngleS, 0.0);
    QVERIFY(near(confirmed.views[0].axes.forward.up, -1, 1e-9));
}

void TestCoverage::positionIsFoundBetweenSamples()
{
    const VehicleData vehicle = straightFlight(10);
    const CameraTrack track = cameraTrackOf(vehicle, {.mount = CameraMount::StraightDown});
    QCOMPARE(track.views[2].timestampUs, 400'000);
    QVERIFY(near(track.views[2].position.northM, 4, 0.01));
}

void TestCoverage::newestPositionStaysForAMoment()
{
    const VehicleData vehicle = straightFlight(10);
    const CameraSettings camera{.mount = CameraMount::StraightDown};
    const auto view = viewAt(vehicle, camera, frameOf(vehicle), 10 * kSecondUs + 200'000);
    QVERIFY(view);
    QVERIFY(near(view->position.northM, 100, 0.1));
    QVERIFY(!viewAt(vehicle, camera, frameOf(vehicle), 20 * kSecondUs));
}

void TestCoverage::gimbalYawAddsToHeading()
{
    VehicleData vehicle;
    const VehicleData flight = straightFlight(2);
    vehicle.positions = flight.positions;
    vehicle.motion = flight.motion;
    vehicle.attitudes.append({.timestampUs = 0, .headingDeg = 60});
    vehicle.cameraAngles.append({.timestampUs = 0, .yawDeg = 30});
    vehicle.cameraAngles.append({.timestampUs = kSecondUs, .yawDeg = 30, .yawFromNorth = true});

    const CameraTrack track = cameraTrackOf(vehicle, {});
    QCOMPARE(track.views.size(), 11u);
    QVERIFY(near(track.views.front().axes.forward.east, 1, 1e-9));  // 60 + 30 is east
    QVERIFY(near(track.views.back().axes.forward.east, 0.5, 1e-9)); // 30 from north
}

void TestCoverage::servoCameraIsMeasuredFromTheHorizon_data()
{
    QTest::addColumn<double>("yawDeg");
    QTest::newRow("forward") << 0.0;
    QTest::newRow("to the right") << 90.0;
    QTest::newRow("backwards") << 180.0;
}

// The servos turn against the lean of the drone, so the camera itself stays at -50.
void TestCoverage::servoCameraIsMeasuredFromTheHorizon()
{
    QFETCH(double, yawDeg);
    VehicleData vehicle = straightFlight(20);
    vehicle.attitudes = {};
    for (int second = 0; second <= 20; ++second) {
        const double leanDeg = second % 2 == 0 ? 0 : 25;
        const std::int64_t timestampUs = second * kSecondUs / 2;
        // The nose goes down, or the right side when the camera looks there.
        const bool sideways = yawDeg == 90;
        vehicle.attitudes.append({.timestampUs = timestampUs, .rollDeg = sideways ? leanDeg : 0, .pitchDeg = sideways ? 0 : -leanDeg});
        const double cameraLeanDeg = yawDeg == 180 ? leanDeg : -leanDeg;
        addCameraAngle(vehicle, {.timestampUs = timestampUs, .pitchDeg = -50 - cameraLeanDeg, .yawDeg = yawDeg});
    }
    QVERIFY(vehicle.cameraLean.isFromBody());
    for (const CameraAngleSample &angle : vehicle.cameraAngles.samples())
        QVERIFY(near(fromHorizon(vehicle, angle).pitchDeg, -50, 1e-6));
    const auto view = viewAt(vehicle, {}, frameOf(vehicle), 5 * kSecondUs + kSecondUs / 2);
    QVERIFY(view);
    QVERIFY(near(view->axes.forward.up, -std::sin(50 * 0.0174532925), 1e-6));
}

void TestCoverage::slowLeanIsNoticedToo()
{
    VehicleData vehicle;
    for (int step = 0; step <= 20; ++step) {
        const std::int64_t timestampUs = step * kSecondUs / 5;
        vehicle.attitudes.append({.timestampUs = timestampUs, .pitchDeg = -1.2 * step});
        addCameraAngle(vehicle, {.timestampUs = timestampUs, .pitchDeg = -90 + 1.2 * step});
    }
    QVERIFY(vehicle.cameraLean.isFromBody());
    QVERIFY(near(fromHorizon(vehicle, vehicle.cameraAngles.samples().back()).pitchDeg, -90, 1e-6));
}

void TestCoverage::levelCameraIgnoresTheLean()
{
    VehicleData vehicle = straightFlight(20);
    vehicle.attitudes = {};
    for (int second = 0; second <= 20; ++second) {
        const std::int64_t timestampUs = second * kSecondUs / 2;
        vehicle.attitudes.append({.timestampUs = timestampUs, .pitchDeg = second % 2 == 0 ? 0.0 : -25.0});
        addCameraAngle(vehicle, {.timestampUs = timestampUs, .pitchDeg = -90});
    }
    QVERIFY(!vehicle.cameraLean.isFromBody());
    const auto view = viewAt(vehicle, {}, frameOf(vehicle), 5 * kSecondUs + kSecondUs / 2);
    QVERIFY(view);
    QVERIFY(near(view->axes.forward.up, -1, 1e-9));
}

void TestCoverage::fixedCameraTiltsWithTheDrone()
{
    const CameraTrack track = cameraTrackOf(straightFlight(1), {.mount = CameraMount::FixedDown});
    // The right side of the drone is 10 degrees lower, so the camera looks to the left.
    const Vector3 forward = track.views.at(0).axes.forward;
    QVERIFY(near(forward.east, -std::sin(10 * 0.0174532925), 1e-6));
    QVERIFY(near(forward.up, -std::cos(10 * 0.0174532925), 1e-6));
}

void TestCoverage::zoomComesFromTheLog()
{
    VehicleData vehicle = straightFlight(2);
    vehicle.cameraFovs.append({.timestampUs = 0, .horizontalDeg = 50});
    vehicle.cameraFovs.append({.timestampUs = kSecondUs, .horizontalDeg = 10});
    CameraSettings settings{.mount = CameraMount::StraightDown, .horizontalFovDeg = 70};

    const CameraTrack zoomed = cameraTrackOf(vehicle, settings);
    QCOMPARE(zoomed.views.front().focalPx, focalPxOf(50, 3840));
    QCOMPARE(zoomed.views.back().focalPx, focalPxOf(10, 3840));

    settings.fovFromLog = false;
    QCOMPARE(cameraTrackOf(vehicle, settings).views.back().focalPx, focalPxOf(70, 3840));
}

void TestCoverage::zoomWithoutAnAngleIsNoticed()
{
    constexpr std::int64_t secondUs = 1'000'000;
    VehicleData vehicle;
    vehicle.packets.append({.timestampUs = 20 * secondUs});
    vehicle.cameraFovs.append({.timestampUs = 0, .horizontalDeg = 60});
    QVERIFY(!isZoomNotReported(vehicle));

    VehicleData commanded = vehicle;
    commanded.cameraZooms.append({.timestampUs = 5 * secondUs, .percent = NAN});
    QVERIFY(isZoomNotReported(commanded));
    commanded.cameraFovs.append({.timestampUs = 6 * secondUs, .horizontalDeg = 30});
    QVERIFY(!isZoomNotReported(commanded));

    // The command changed nothing, and later the zoom did move.
    vehicle.cameraZooms.append({.timestampUs = 1 * secondUs, .percent = 50});
    vehicle.cameraZooms.append({.timestampUs = 2 * secondUs, .percent = NAN});
    vehicle.cameraZooms.append({.timestampUs = 3 * secondUs, .percent = 50});
    QVERIFY(!isZoomNotReported(vehicle));
    vehicle.cameraZooms.append({.timestampUs = 19 * secondUs, .percent = 80});
    QVERIFY(!isZoomNotReported(vehicle)); // the angle may still come
    vehicle.packets.append({.timestampUs = 23 * secondUs});
    QVERIFY(isZoomNotReported(vehicle));
}

void TestCoverage::timeWithoutSatellitesIsSeparate()
{
    VehicleData vehicle = straightFlight(20);
    vehicle.gps = {};
    for (int second = 0; second <= 20; ++second)
        vehicle.gps.append({.timestampUs = second * kSecondUs, .hasFix = second != 5 && second != 6});
    const CameraTrack track = cameraTrackOf(vehicle, {.mount = CameraMount::StraightDown});
    QVERIFY(near(track.withoutPositionS, 2, 0.21));
    for (const CameraView &view : track.views)
        QVERIFY(view.timestampUs < 5 * kSecondUs || view.timestampUs >= 7 * kSecondUs);
}

void TestCoverage::dataGapIsNotFilledIn()
{
    VehicleData vehicle = straightFlight(10);
    const VehicleData later = straightFlight(30);
    const auto appendLate = [](const auto &from, auto &to) {
        for (const auto &sample : from.samples()) {
            if (sample.timestampUs >= 20 * kSecondUs)
                to.append(sample);
        }
    };
    appendLate(later.positions, vehicle.positions);
    appendLate(later.motion, vehicle.motion);
    appendLate(later.attitudes, vehicle.attitudes);
    appendLate(later.gps, vehicle.gps);

    const CameraTrack track = cameraTrackOf(vehicle, {.mount = CameraMount::StraightDown});
    QVERIFY(near(track.withoutPositionS, 10, 0.21));
    for (const CameraView &view : track.views)
        QVERIFY(view.timestampUs <= 10 * kSecondUs || view.timestampUs >= 20 * kSecondUs);
}

void TestCoverage::droneOnTheGroundFilmsNothing()
{
    VehicleData vehicle = straightFlight(5);
    vehicle.motion = {};
    for (int second = 0; second <= 5; ++second)
        vehicle.motion.append({.timestampUs = second * kSecondUs, .altitudeAboveHomeM = 0.3});
    const CameraTrack track = cameraTrackOf(vehicle, {.mount = CameraMount::StraightDown});
    QVERIFY(track.views.empty());
    QCOMPARE(track.withoutPositionS, 0.0);
}

void TestCoverage::photosReplaceTheFlight()
{
    VehicleData vehicle = straightFlight(10);
    // A little aside from the telemetry: the report of a photo is more exact.
    const GeoPoint place = LocalFrame(kHome).toGeo({3, 42});
    vehicle.photos.append({4 * kSecondUs, place.latitudeDeg, place.longitudeDeg, 48});
    vehicle.photos.append({5 * kSecondUs, place.latitudeDeg, place.longitudeDeg, 0.2}); // on the ground

    CameraSettings settings{.mount = CameraMount::StraightDown};
    QCOMPARE(cameraTrackOf(vehicle, settings).views.size(), 51u);
    settings.onlyPhotos = true;
    const CameraTrack track = cameraTrackOf(vehicle, settings);
    QCOMPARE(track.views.size(), 1u);
    QCOMPARE(track.views[0].timestampUs, 4 * kSecondUs);
    QVERIFY(near(track.views[0].position.eastM, 3, 0.01));
    QVERIFY(near(track.views[0].position.northM, 42, 0.01));
    QCOMPARE(track.views[0].heightAboveHomeM, 48.0);
    QCOMPARE(track.withoutPositionS, 0.0);
}

void TestCoverage::photoWithoutAngleIsCounted()
{
    VehicleData vehicle = straightFlight(10);
    vehicle.photos.append({4 * kSecondUs, kHome.latitudeDeg, kHome.longitudeDeg, 50});
    const CameraTrack track = cameraTrackOf(vehicle, {.onlyPhotos = true});
    QVERIFY(track.views.empty());
    QCOMPARE(track.photosWithoutAngle, 1);
}

void TestCoverage::everyPhotoIsAMoment()
{
    CameraTrack track{.views = {viewFrom({0, 0}), viewFrom({0, 2}, kSecondUs / 2), viewFrom({0, 4}, kSecondUs)}};
    QCOMPARE(historyIn(track, {0, 0}, 5).moments.size(), 1u);
    track.onlyPhotos = true;
    QCOMPARE(historyIn(track, {0, 0}, 5).moments.size(), 3u);
}

void TestCoverage::onlyRecordedTimeCounts()
{
    VehicleData vehicle = straightFlight(60);
    CameraSettings settings{.mount = CameraMount::StraightDown};
    settings.recorded = std::vector<TimeRange>{{10 * kSecondUs, 20 * kSecondUs}, {15 * kSecondUs, 21 * kSecondUs}};
    const CameraTrack track = cameraTrackOf(vehicle, settings);
    QCOMPARE(track.views.size(), 11u * 5 + 1);
    QCOMPARE(track.views.front().timestampUs, 10 * kSecondUs);
    QCOMPARE(track.views.back().timestampUs, 21 * kSecondUs);
    // Nothing was recorded, unlike when it is not known.
    settings.recorded = std::vector<TimeRange>{};
    QVERIFY(cameraTrackOf(vehicle, settings).views.empty());
}

void TestCoverage::siteIsSplitIntoThreeParts()
{
    // One frame fills x from -23.3 to 23.3. The second one is higher: 4.9 cm per pixel.
    std::vector<CameraView> views{viewFrom({0, 0})};
    CameraView high = viewFrom({100, 0});
    high.heightAboveHomeM = 200;
    views.push_back(high);
    const auto site = rectangle(-60, -10, 60, 10);

    const CoverageSummary fine = summaryOf(coverageOf(views, site), 2);
    QVERIFY(near(fine.areaM2(), 2400, 30));
    QVERIFY(near(fine.detailedM2, 46.6 * 20, 20));
    QVERIFY(near(fine.coarseM2, (60 - 23.3) * 20, 20)); // the high frame starts at x = 6.7
    QVERIFY(near(fine.missedM2, (60 - 23.3) * 20, 20));

    const CoverageSummary rough = summaryOf(coverageOf(views, site), 5);
    QVERIFY(near(rough.detailedM2, (23.3 + 60) * 20, 20));
    QCOMPARE(rough.coarseM2, 0.0);
}

void TestCoverage::siteCanHaveAnyShape()
{
    const std::vector<GroundPoint> corner{{0, 0}, {20, 0}, {20, 20}, {15, 20}, {15, 5}, {0, 5}};
    const CoverageSummary summary = summaryOf(coverageOf({}, corner), 5);
    QVERIFY(near(summary.areaM2(), 175, 3));
    QCOMPARE(summary.missedM2, summary.areaM2());
    QCOMPARE(summary.gaps.size(), 1u);
}

void TestCoverage::gapsAreFoundAndSorted()
{
    // Two frames with free space of 13.4 m between them and 26.7 m after the second one.
    const std::vector<CameraView> views{viewFrom({23.3, 0}), viewFrom({83.3, 0})};
    const CoverageSummary summary = summaryOf(coverageOf(views, rectangle(0, -10, 133.3, 10)), 5);
    QCOMPARE(summary.gaps.size(), 2u);
    QVERIFY(near(summary.gaps[0].areaM2, 26.7 * 20, 20));
    QVERIFY(near(summary.gaps[0].center.eastM, 120, 1));
    QVERIFY(near(summary.gaps[1].areaM2, 13.4 * 20, 20));
    QVERIFY(near(summary.gaps[1].center.eastM, 53.3, 1));
}

void TestCoverage::centerOfACurvedGapIsInside()
{
    // The frame fills the middle of the site, so the gap is a ring around it.
    const CoverageGrid grid = coverageOf(std::vector{viewFrom({0, 0})}, rectangle(-50, -50, 50, 50));
    const CoverageSummary summary = summaryOf(grid, 5);
    QCOMPARE(summary.gaps.size(), 1u);
    QVERIFY(!lookAt(viewFrom({0, 0}), summary.gaps[0].center));
}

void TestCoverage::withoutSiteTheGridTakesEverythingFilmed()
{
    const CoverageGrid grid = coverageOf(std::vector{viewFrom({0, 0}), viewFrom({100, 0})}, {});
    QVERIFY(near(grid.columns * grid.cellM, 146.6, 1));
    QVERIFY(near(grid.rows * grid.cellM, 26.2, 1));
    QVERIFY(near(summaryOf(grid, 5).detailedM2, 2 * 46.6 * 26.2, 60));
}

void TestCoverage::emptyDataGivesEmptyGrid()
{
    QVERIFY(coverageOf({}, {}).cmPerPixel.empty());
    // All corners on one line.
    QVERIFY(coverageOf({}, std::vector<GroundPoint>{{0, 0}, {10, 0}, {20, 0}}).cmPerPixel.empty());
    QCOMPARE(summaryOf({}, 5).areaM2(), 0.0);
    QVERIFY(cameraTrackOf({}, {}).views.empty());
}

void TestCoverage::placeHasOneMomentPerPass()
{
    std::vector<CameraView> views;
    for (int i = 0; i <= 20; ++i) // there, 2 m a step
        views.push_back(viewFrom({0, -20.0 + 2 * i}, i * kSecondUs / 5));
    for (int i = 0; i <= 20; ++i) // and back a minute later
        views.push_back(viewFrom({5, 20.0 - 2 * i}, 60 * kSecondUs + i * kSecondUs / 5));

    const PlaceHistory history = historyIn({.views = views}, {0, 0}, 5);
    QCOMPARE(history.moments.size(), 2u);
    // The place is in the frame within 13.1 m, that is 6 steps before and after.
    QVERIFY((history.moments[0].range == TimeRange{4 * kSecondUs / 5, 16 * kSecondUs / 5}));
    // The best frame is the one right above.
    QCOMPARE(history.moments[0].bestUs, 2 * kSecondUs);
    QVERIFY(near(history.moments[0].best.angleDeg, 0, 0.01));
    QVERIFY(historyIn({.views = views}, {500, 0}, 5).moments.empty());
}

void TestCoverage::finestMomentComesFirst()
{
    CameraView low = viewFrom({0, 0}, 100 * kSecondUs);
    low.heightAboveHomeM = 20;
    const PlaceHistory history = historyIn({.views = {viewFrom({0, 0}), low}}, {0, 0}, 5);
    QCOMPARE(history.moments.size(), 2u);
    QCOMPARE(history.moments[0].bestUs, 100 * kSecondUs);
    QVERIFY(near(history.moments[0].best.cmPerPixel, 0.486, 0.001));
}

void TestCoverage::clearlyFinerFrameWinsOverSteeperOne()
{
    CameraView low = viewFrom({2, 0}, 0);
    low.heightAboveHomeM = 20;
    const PlaceHistory history = historyIn({.views = {low, viewFrom({0, 0}, kSecondUs / 5)}}, {0, 0}, 5);
    QCOMPARE(history.moments.size(), 1u);
    QCOMPARE(history.moments[0].bestUs, 0);
}

void TestCoverage::directionsNeedTheRequiredDetail()
{
    // From above, from the south, from the east. The tilted frames have 2.4 cm per pixel.
    const std::vector<CameraView> views{
        viewFrom({0, 0}), viewFrom({0, -50}, 10 * kSecondUs, -45, 0),
        viewFrom({50, 0}, 20 * kSecondUs, -45, 270), viewFrom({50, 2}, 30 * kSecondUs, -45, 270)};
    const CameraTrack track{.views = views};
    QCOMPARE(historyIn(track, {0, 0}, 5).directionCount, 3);
    QCOMPARE(historyIn(track, {0, 0}, 2).directionCount, 1);
    QCOMPARE(historyIn(track, {0, 0}, 1).directionCount, 0);
}

void TestCoverage::flightsShareTheirHistory()
{
    // The second flight has an earlier time, as if its log was added later. Both look in turn.
    CameraView low = viewFrom({0, 0}, kSecondUs);
    low.heightAboveHomeM = 20;
    const std::vector<CameraTrack> tracks{{.views = {viewFrom({0, -50}, 10 * kSecondUs, -45, 0)}},
                                          {.views = {low, viewFrom({50, 0}, 9 * kSecondUs, -45, 270)}}};
    const PlaceHistory history = historyOf(tracks, {0, 0}, 5);
    QCOMPARE(history.moments.size(), 3u);
    QCOMPARE(history.moments[0].track, 1u);
    QCOMPARE(history.moments[0].bestUs, kSecondUs);
    QCOMPARE(history.moments[1].track, 0u);
    QCOMPARE(history.moments[2].track, 1u);
    QCOMPARE(history.directionCount, 3);
}

void TestCoverage::addedFlightKeepsItsOwnTakeoffPoint()
{
    // It took off 100 m to the west on ground that is 30 m higher.
    const VehicleData vehicle = straightFlight(10);
    const LocalFrame frame(LocalFrame(kHome).toGeo({100, 0}));
    const CameraTrack track =
        cameraTrackOf(vehicle, {.mount = CameraMount::StraightDown}, {}, {.frame = frame, .takeoffHeightM = 30});
    QCOMPARE(track.views.size(), 51u);
    QVERIFY(near(track.views[0].position.eastM, -100, 0.1));
    QCOMPARE(track.views[0].heightAboveHomeM, 80.0);
}

void TestCoverage::lowerGroundIsCoveredWider()
{
    const std::vector<CameraView> views{viewFrom({0, 0})};
    const Ground valley({-500, -500}, 500, 3, std::vector<float>(9, -50));
    const std::vector<GroundPoint> site = rectangle(-60, -60, 60, 60);
    const CoverageSummary flat = summaryOf(coverageOf(views, site), 5);
    const CoverageSummary deep = summaryOf(coverageOf(views, site, valley), 5);
    QVERIFY(near(deep.detailedM2 / flat.detailedM2, 4, 0.1));
    // The detail is only half as fine.
    QVERIFY(near(summaryOf(coverageOf(views, site, valley), 2).detailedM2, 0, 0.1));
}

QTEST_GUILESS_MAIN(TestCoverage)
#include "tst_coverage.moc"
