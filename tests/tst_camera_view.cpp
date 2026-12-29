// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/camera_view.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

constexpr double kFovDeg = 50;
constexpr double kHeightM = 50;

CameraView view(double headingDeg, double pitchDeg, double rollDeg = 0)
{
    return {
        .heightAboveHomeM = kHeightM,
        .axes = axesOf(headingDeg, pitchDeg, rollDeg),
        .focalPx = focalPxOf(kFovDeg, 3840),
        .halfWidthPx = 1920,
        .halfHeightPx = 1080,
    };
}

bool near(double value, double expected, double tolerance = 0.01)
{
    return std::abs(value - expected) < tolerance;
}

bool near(const GroundPoint &point, double eastM, double northM)
{
    return near(point.eastM, eastM) && near(point.northM, northM);
}

// Rises to the north by the given number of metres per metre.
Ground slope(double rise, double heightAtOriginM = 0)
{
    const auto at = [&](double northM) { return float(heightAtOriginM + rise * northM); };
    return Ground({-1000, -1000}, 1000, 3,
                  {at(-1000), at(-1000), at(-1000), at(0), at(0), at(0), at(1000), at(1000), at(1000)});
}

// A ridge from west to east, 60 m north of the camera.
Ground ridge(float heightM)
{
    std::vector<float> heights;
    for (int row = 0; row <= 20; ++row)
        heights.insert(heights.end(), 21, row == 16 ? heightM : 0.0F);
    return Ground({-100, -100}, 10, 21, heights);
}

} // namespace

class TestCameraView : public QObject
{
    Q_OBJECT

private slots:
    void detailMatchesSeparateCalculation_data();
    void detailMatchesSeparateCalculation();
    void placeOutsideTheFrameIsNotSeen();
    void topOfThePictureFollowsHeading();
    void positiveRollShowsTheLeftSide();
    void directionPointsFromPlaceToCamera();
    void footprintIsARectangleFromAbove();
    void horizonCutsTheFootprint();
    void noGroundAboveTheHorizon();
    void lowerGroundIsFartherAndWider();
    void slopeStretchesTheFootprint();
    void hillHidesThePlaceBehindIt();
    void lowHillHidesNothing();
    void placeAndPictureMatch_data();
    void placeAndPictureMatch();
    void picturePointHasASide();
    void noPlaceBehindTheHorizon();
};

// The numbers come from a separate Python script that looks for the ground point of each
// ray in a different way.
void TestCameraView::detailMatchesSeparateCalculation_data()
{
    QTest::addColumn<double>("pitchDeg");
    QTest::addColumn<double>("eastM");
    QTest::addColumn<double>("northM");
    QTest::addColumn<double>("cmPerPixel");
    QTest::addColumn<double>("angleDeg");
    QTest::newRow("down, center") << -90.0 << 0.0 << 0.0 << 1.2143 << 0.0;
    QTest::newRow("down, side") << -90.0 << 23.073 << 0.0 << 1.2143 << 24.771;
    QTest::newRow("45, center") << -45.0 << 0.0 << 50.0 << 2.4281 << 45.0;
    QTest::newRow("45, side") << -45.0 << 32.629 << 50.0 << 2.5541 << 50.055;
    QTest::newRow("45, far edge") << -45.0 << 0.0 << 82.077 << 4.2354 << 58.651;
    QTest::newRow("45, near edge") << -45.0 << 0.0 << 30.459 << 1.5719 << 31.349;
    QTest::newRow("30, corner") << -30.0 << 26.426 << 54.892 << 2.6792 << 50.623;
}

void TestCameraView::detailMatchesSeparateCalculation()
{
    QFETCH(double, pitchDeg);
    QFETCH(double, eastM);
    QFETCH(double, northM);
    QFETCH(double, cmPerPixel);
    QFETCH(double, angleDeg);
    const auto look = lookAt(view(0, pitchDeg), {eastM, northM});
    QVERIFY(look);
    QVERIFY(near(look->cmPerPixel, cmPerPixel, 0.001));
    QVERIFY(near(look->angleDeg, angleDeg));
}

void TestCameraView::placeOutsideTheFrameIsNotSeen()
{
    const CameraView down = view(0, -90);
    QVERIFY(lookAt(down, {23.2, 0}));
    QVERIFY(!lookAt(down, {23.4, 0}));
    QVERIFY(lookAt(down, {0, 13.0}));
    QVERIFY(!lookAt(down, {0, 13.2}));
    QVERIFY(!lookAt(view(0, -45), {0, -50})); // behind the camera
}

void TestCameraView::topOfThePictureFollowsHeading()
{
    const CameraAxes east = axesOf(90, -90, 0);
    QVERIFY(near(east.forward.up, -1));
    QVERIFY(near(east.down.east, -1)); // the bottom of the picture is behind
    QVERIFY(near(east.right.north, -1));

    // The frame is wider than high, so a turn swaps its sides on the ground.
    QVERIFY(!lookAt(view(0, -90), {0, 20}));
    QVERIFY(lookAt(view(90, -90), {0, 20}));
}

void TestCameraView::positiveRollShowsTheLeftSide()
{
    // The right side goes down, so a camera below the drone swings to the left.
    const CameraAxes body = axesOf(0, 0, 10);
    QVERIFY(body.right.up < 0);
    QVERIFY(body.down.east < 0);
}

void TestCameraView::directionPointsFromPlaceToCamera()
{
    const auto look = lookAt(view(0, -45), {0, 50});
    QVERIFY(look);
    QVERIFY(near(look->directionDeg, 180));
    const auto fromEast = lookAt(view(270, -45), {-50, 0});
    QVERIFY(fromEast);
    QVERIFY(near(fromEast->directionDeg, 90));
}

void TestCameraView::footprintIsARectangleFromAbove()
{
    const auto footprint = footprintOf(view(0, -90));
    QCOMPARE(footprint.size(), 4u);
    QVERIFY(near(footprint[0], -23.315, 13.115));
    QVERIFY(near(footprint[1], 23.315, 13.115));
    QVERIFY(near(footprint[2], 23.315, -13.115));
    QVERIFY(near(footprint[3], -23.315, -13.115));
}

void TestCameraView::horizonCutsTheFootprint()
{
    const CameraView forward = view(0, 0);
    const auto footprint = footprintOf(forward);
    QCOMPARE(footprint.size(), 4u);
    double farthestM = 0;
    for (const GroundPoint &corner : footprint)
        farthestM = std::max(farthestM, corner.northM);
    QVERIFY(near(farthestM, kHeightM / std::tan(10 * 0.0174532925)));
    // Places follow the same limit.
    QVERIFY(lookAt(forward, {0, farthestM - 1}));
    QVERIFY(!lookAt(forward, {0, farthestM + 1}));
}

void TestCameraView::noGroundAboveTheHorizon()
{
    QVERIFY(footprintOf(view(0, 30)).empty());
    CameraView onGround = view(0, -90);
    onGround.heightAboveHomeM = 0;
    QVERIFY(footprintOf(onGround).empty());
    QVERIFY(!lookAt(onGround, {0, 0}));
}

void TestCameraView::lowerGroundIsFartherAndWider()
{
    // The ground is 50 m below the takeoff point, so the camera is twice as high.
    const auto look = lookAt(view(0, -90), {0, 0}, slope(0, -50));
    QVERIFY(look.has_value());
    QVERIFY(near(look->cmPerPixel, 2 * 1.2143));
    const std::vector<GroundPoint> flat = footprintOf(view(0, -90));
    const std::vector<GroundPoint> footprint = footprintOf(view(0, -90), slope(0, -50));
    QCOMPARE(footprint.size(), 4U);
    for (std::size_t i = 0; i < footprint.size(); ++i)
        QVERIFY(near(footprint[i].eastM, 2 * flat[i].eastM, 0.1));
}

void TestCameraView::slopeStretchesTheFootprint()
{
    const Ground ground = slope(0.5);
    const std::vector<GroundPoint> footprint = footprintOf(view(0, -45), ground);
    QCOMPARE(footprint.size(), 4U);
    // The middle ray falls one metre for each metre to the north, and the ground rises by half.
    const GroundPoint middle{0, 100.0 / 3};
    QVERIFY(near(lookAt(view(0, -45), middle, ground)->angleDeg, 45));
    for (const GroundPoint &corner : footprint) {
        // Every corner lies at the edge of the picture.
        const auto between = [&](double share) {
            return GroundPoint{std::lerp(middle.eastM, corner.eastM, share), std::lerp(middle.northM, corner.northM, share)};
        };
        QVERIFY(lookAt(view(0, -45), between(0.99), ground).has_value());
        QVERIFY(!lookAt(view(0, -45), between(1.01), ground));
    }
    const std::vector<GroundPoint> reach = reachOf(view(0, -45), ground);
    QCOMPARE(reach.size(), 2U);
    for (const GroundPoint &corner : footprint) {
        QVERIFY(corner.eastM >= reach[0].eastM && corner.eastM <= reach[1].eastM);
        QVERIFY(corner.northM >= reach[0].northM && corner.northM <= reach[1].northM);
    }
}

void TestCameraView::hillHidesThePlaceBehindIt()
{
    QVERIFY(lookAt(view(0, -30), {0, 80}).has_value());
    QVERIFY(!lookAt(view(0, -30), {0, 80}, ridge(30)));
    // The camera still sees what lies in front.
    QVERIFY(lookAt(view(0, -30), {0, 51}, ridge(30)).has_value());
}

void TestCameraView::lowHillHidesNothing()
{
    QVERIFY(lookAt(view(0, -30), {0, 80}, ridge(8)).has_value());
}

void TestCameraView::placeAndPictureMatch_data()
{
    QTest::addColumn<double>("pitchDeg");
    QTest::addColumn<double>("rollDeg");
    QTest::addColumn<double>("rise");
    QTest::newRow("down") << -90.0 << 0.0 << 0.0;
    QTest::newRow("forward") << -45.0 << 0.0 << 0.0;
    QTest::newRow("tilted") << -60.0 << 12.0 << 0.0;
    QTest::newRow("on a slope") << -45.0 << 5.0 << 0.2;
}

void TestCameraView::placeAndPictureMatch()
{
    QFETCH(double, pitchDeg);
    QFETCH(double, rollDeg);
    QFETCH(double, rise);
    const Ground ground = rise == 0 ? Ground() : slope(rise);
    const CameraView camera = view(120, pitchDeg, rollDeg);
    for (const double right : {0.01, 0.3, 0.5, 0.99}) {
        for (const double down : {0.01, 0.5, 0.8, 0.99}) {
            const auto place = groundOf(camera, {right, down}, ground);
            QVERIFY(place.has_value());
            const auto back = pictureOf(camera, *place, ground);
            QVERIFY(back.has_value());
            QVERIFY(near(back->right, right, 0.0005));
            QVERIFY(near(back->down, down, 0.0005));
        }
    }
}

void TestCameraView::picturePointHasASide()
{
    // The camera looks down and its top points to the east, so south is on the right.
    const CameraView camera = view(90, -90);
    const auto south = pictureOf(camera, {0, -10});
    QVERIFY(south && south->right > 0.6 && near(south->down, 0.5));
    const auto east = pictureOf(camera, {10, 0});
    QVERIFY(east && east->down < 0.4 && near(east->right, 0.5));
    QVERIFY(!pictureOf(camera, {0, -100}));
}

void TestCameraView::noPlaceBehindTheHorizon()
{
    const CameraView camera = view(0, 0);
    QVERIFY(!groundOf(camera, {0.5, 0.2}));
    QVERIFY(!groundOf(camera, {0.5, 0.5}));
    QVERIFY(groundOf(camera, {0.5, 0.99}).has_value());
}

QTEST_GUILESS_MAIN(TestCameraView)
#include "tst_camera_view.moc"
