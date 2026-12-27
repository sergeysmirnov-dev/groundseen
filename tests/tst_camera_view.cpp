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

QTEST_GUILESS_MAIN(TestCameraView)
#include "tst_camera_view.moc"
