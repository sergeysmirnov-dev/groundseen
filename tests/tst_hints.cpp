// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/camera_path.h"
#include "hints/hint_groups.h"
#include "hints/hint_places.h"
#include "hints/look_times.h"
#include "hints/picture_shift.h"

#include <QTest>

#include <algorithm>
#include <cmath>

using namespace groundseen;

namespace {

Finding finding(double left, double top, double sizePx, double confidence)
{
    return {.box = {left, top, left + sizePx, top + sizePx}, .confidence = confidence};
}

Sighting sighting(double timeS, double eastM, double northM, double confidence = 0.5)
{
    return {.timestampUs = std::int64_t(timeS * 1e6),
            .finding = {.box = {}, .confidence = confidence},
            .place = {eastM, northM}};
}

HintSpot spot(double timeS, double eastM, double northM)
{
    const auto timeUs = std::int64_t(timeS * 1e6);
    return {.range = {timeUs, timeUs + 1'000'000}, .place = GroundPoint{eastM, northM}};
}

using Groups = std::vector<std::vector<std::size_t>>;

StripSighting onStrip(double timeS, double left, double top, double size = 0.02)
{
    return {.timeUs = std::int64_t(timeS * 1e6), .box = {left, top, left + size, top + size}};
}

// A piece of a large area with dark and light spots of different sizes.
SmallPicture groundFrom(int leftPx, int topPx, int seed = 0)
{
    constexpr int widthPx = 1920;
    constexpr int heightPx = 1080;
    std::vector<std::uint8_t> rgb;
    rgb.reserve(widthPx * heightPx * 3);
    for (int y = topPx; y < topPx + heightPx; ++y) {
        for (int x = leftPx; x < leftPx + widthPx; ++x) {
            const double spots = std::sin(x / (97.0 + 70 * seed)) * std::sin(y / (71.0 - 30 * seed))
                + std::sin(x / 233.0 + (1 - 2 * seed) * y / 311.0);
            rgb.insert(rgb.end(), 3, std::uint8_t(120 + 50 * spots));
        }
    }
    return smallPictureOf({.rgb = rgb.data(), .widthPx = widthPx, .heightPx = heightPx, .bytesPerLine = widthPx * 3});
}

// A camera 50 m above the ground that looks straight down. Its picture is 70 m wide and 39 m high.
CameraView viewFromAbove(double northM, double headingDeg = 0)
{
    return {.position = {0, northM},
            .heightAboveHomeM = 50,
            .axes = axesOf(headingDeg, -90, 0),
            .focalPx = focalPxOf(70, 1920),
            .halfWidthPx = 960,
            .halfHeightPx = 540};
}

std::vector<std::int64_t> timesAt(double speedMps)
{
    return lookTimes(0, 10'000'000, [speedMps](std::int64_t timeUs) { return viewFromAbove(speedMps * timeUs / 1e6); });
}

int looksAt(const GroundPoint &place, const std::vector<std::int64_t> &times, double speedMps)
{
    return int(std::ranges::count_if(times, [&](std::int64_t timeUs) {
        return pictureOf(viewFromAbove(speedMps * timeUs / 1e6), place).has_value();
    }));
}

} // namespace

class TestHints : public QObject
{
    Q_OBJECT

private slots:
    void tilesCoverThePicture_data();
    void tilesCoverThePicture();
    void makesNoTilesOfNothing();
    void leavesOneFindingOfTwoTiles();
    void keepsNeighbours();
    void joinsPicturesOfOnePerson();
    void followsAWalkingPerson();
    void keepsTwoPeopleOfOnePictureApart();
    void startsANewPlaceFarAway();
    void walkerStaysOnePlace();
    void surestPlaceComesFirst();
    void crowdIsOneGroup();
    void fewHintsAreNoGroup();
    void laterHintsKeepTheGroups();
    void groupsWithoutPlacesByTime();
    void dropsStripsAtTheSeam();
    void joinsPicturesOnTheStrip();
    void keepsPeopleOnTheStripApart();
    void measuresHowThePictureMoved();
    void plainPictureDoesNotMove();
    void otherPlaceHasNoShift();
    void followsTheCamera();
    void measuresAPersonInPixels();
    void judgesTheWholePicture();
    void looksSeldomAtAStillPicture();
    void looksOftenInAFastFlight_data();
    void looksOftenInAFastFlight();
    void looksOftenWhileTheCameraTurns();
    void keepsThePaceWithoutTheCameraDirection();
};

void TestHints::tilesCoverThePicture_data()
{
    QTest::addColumn<int>("widthPx");
    QTest::addColumn<int>("heightPx");
    QTest::addColumn<int>("count");
    QTest::newRow("4K") << 3840 << 2160 << 9 * 5;
    QTest::newRow("smaller than a tile") << 320 << 256 << 1;
    QTest::newRow("exactly a tile") << 512 << 512 << 1;
    QTest::newRow("one pixel more") << 513 << 512 << 2;
}

void TestHints::tilesCoverThePicture()
{
    QFETCH(const int, widthPx);
    QFETCH(const int, heightPx);
    constexpr int tilePx = 512;
    constexpr int overlapPx = 64;
    const std::vector<PictureBox> tiles = tilesOf(widthPx, heightPx, tilePx, overlapPx);
    QTEST(int(tiles.size()), "count");

    // Everything that is not larger than the overlap has to be whole in at least one tile.
    const double sizePx = std::min({overlapPx, widthPx, heightPx});
    for (double top = 0; top + sizePx <= heightPx; top += 16) {
        for (double left = 0; left + sizePx <= widthPx; left += 16) {
            QVERIFY(std::ranges::any_of(tiles, [&](const PictureBox &tile) {
                return tile.left <= left && tile.top <= top && tile.right >= left + sizePx
                    && tile.bottom >= top + sizePx;
            }));
        }
    }
    for (const PictureBox &tile : tiles) {
        QVERIFY(tile.left >= 0 && tile.top >= 0);
        QVERIFY(tile.right <= std::max(widthPx, tilePx) && tile.bottom <= std::max(heightPx, tilePx));
    }
}

void TestHints::makesNoTilesOfNothing()
{
    QVERIFY(tilesOf(0, 0, 512, 64).empty());
    QVERIFY(tilesOf(640, 480, 0, 0).empty());
}

void TestHints::leavesOneFindingOfTwoTiles()
{
    // The second one was cut by the edge of its tile.
    const Finding whole = finding(500, 100, 40, 0.8);
    const Finding part{.box = {500, 100, 515, 140}, .confidence = 0.6};
    const std::vector<Finding> kept = withoutRepeats({part, whole});
    QCOMPARE(kept.size(), 1u);
    QCOMPARE(kept.front().box, whole.box);
}

void TestHints::keepsNeighbours()
{
    const std::vector<Finding> kept = withoutRepeats({finding(100, 100, 40, 0.5), finding(130, 100, 40, 0.7)});
    QCOMPARE(kept.size(), 2u);
    QCOMPARE(kept.front().confidence, 0.7);
}

void TestHints::joinsPicturesOfOnePerson()
{
    const std::vector<HintPlace> places = placesOf(
        {sighting(10, 0, 0, 0.4), sighting(10.5, 2, 1, 0.9), sighting(11, -1, 1, 0.6)});
    QCOMPARE(places.size(), 1u);
    QCOMPARE(places.front().sightingCount, 3);
    QCOMPARE(places.front().range, (TimeRange{10'000'000, 11'000'000}));
    QCOMPARE(places.front().best.timestampUs, 10'500'000);
}

void TestHints::followsAWalkingPerson()
{
    std::vector<Sighting> sightings;
    for (int second = 0; second <= 60; ++second)
        sightings.push_back(sighting(second, second * 1.4, 0));
    QCOMPARE(placesOf(sightings).size(), 1u);
}

void TestHints::keepsTwoPeopleOfOnePictureApart()
{
    std::vector<Sighting> sightings;
    for (int second = 0; second < 5; ++second) {
        sightings.push_back(sighting(second, 0, 0));
        sightings.push_back(sighting(second, 2, 0));
    }
    const std::vector<HintPlace> places = placesOf(sightings);
    QCOMPARE(places.size(), 2u);
    QCOMPARE(places[0].sightingCount, 5);
    QCOMPARE(places[1].sightingCount, 5);
    QVERIFY(std::abs(places[0].best.place.eastM - places[1].best.place.eastM) == 2);
}

void TestHints::startsANewPlaceFarAway()
{
    QCOMPARE(placesOf({sighting(0, 0, 0), sighting(1, 20, 0)}).size(), 2u);
    // Even after a long time not everybody around is the same person.
    QCOMPARE(placesOf({sighting(0, 0, 0), sighting(600, 40, 0)}).size(), 2u);
    QVERIFY(placesOf({}).empty());
}

void TestHints::walkerStaysOnePlace()
{
    // Straight through the takeoff point, 150 m in all, while many others stand far away.
    std::vector<Sighting> sightings;
    for (int second = -50; second <= 50; ++second) {
        sightings.push_back(sighting(second, second * 1.5, -second * 1.5));
        sightings.push_back(sighting(second, 1000 + second * 40, 500));
    }
    const std::vector<HintPlace> places = placesOf(sightings);
    QCOMPARE(places.size(), 102u);
    QCOMPARE(std::ranges::max(places, {}, &HintPlace::sightingCount).sightingCount, 101);
}

void TestHints::surestPlaceComesFirst()
{
    const std::vector<HintPlace> places = placesOf({sighting(0, 0, 0, 0.3), sighting(1, 100, 0, 0.8)});
    QCOMPARE(places.size(), 2u);
    QCOMPARE(places.front().best.finding.confidence, 0.8);
}

void TestHints::crowdIsOneGroup()
{
    // One person stands apart, and later the drone comes back.
    const std::vector<HintSpot> spots{spot(0, 0, 0), spot(0, 5, 0), spot(1, 80, 0), spot(2, 10, 0), spot(20, 0, 20),
                                      spot(300, 0, 0), spot(301, 3, 0), spot(302, 6, 0), spot(303, 9, 0)};
    QCOMPARE(groupsOf(spots), (Groups{{0, 1, 3, 4}, {2}, {5, 6, 7, 8}}));
    QVERIFY(groupsOf({}).empty());
}

void TestHints::fewHintsAreNoGroup()
{
    QCOMPARE(groupsOf({spot(0, 0, 0), spot(1, 90, 0), spot(2, 5, 0), spot(3, 10, 0)}), (Groups{{0}, {1}, {2}, {3}}));
}

void TestHints::laterHintsKeepTheGroups()
{
    // People stand all along a road, and the drone follows it.
    std::vector<HintSpot> spots;
    for (int i = 0; i < 60; ++i)
        spots.push_back(spot(i, i * 5, 0));
    const Groups all = groupsOf(spots);
    QVERIFY(all.size() > 5);
    for (std::size_t count = 10; count < spots.size(); ++count) {
        const Groups before = groupsOf({spots.begin(), spots.begin() + std::ptrdiff_t(count)});
        for (std::size_t i = 0; i + 4 < before.size(); ++i) // the last one is still small
            QCOMPARE(before[i], all[i]);
    }
}

void TestHints::groupsWithoutPlacesByTime()
{
    const auto unplaced = [](double timeS) { return HintSpot{.range = spot(timeS, 0, 0).range}; };
    const std::vector<HintSpot> spots{unplaced(0), spot(0, 0, 0), unplaced(1), unplaced(2), unplaced(3), unplaced(15)};
    QCOMPARE(groupsOf(spots), (Groups{{0, 2, 3, 4}, {1}, {5}}));
}

void TestHints::dropsStripsAtTheSeam()
{
    const PictureBox tile{576, 0, 1344, 768};
    QVERIFY(isStripAtSeam({576, 200, 608, 700}, tile, 1920, 1080));
    QVERIFY(isStripAtSeam({700, 740, 900, 768}, tile, 1920, 1080));
    // The same shapes away from the seam, at the edge of the picture and a person that was cut in half.
    QVERIFY(!isStripAtSeam({900, 200, 932, 700}, tile, 1920, 1080));
    QVERIFY(!isStripAtSeam({700, 0, 900, 28}, tile, 1920, 1080));
    QVERIFY(!isStripAtSeam({576, 200, 596, 260}, tile, 1920, 1080));
}

void TestHints::joinsPicturesOnTheStrip()
{
    std::vector<StripSighting> sightings;
    for (int second = 0; second <= 30; ++second)
        sightings.push_back(onStrip(second, 0.3 + second * 0.02, 0.4));
    const auto people = peopleOnStrip(sightings);
    QCOMPARE(people.size(), 1u);
    QCOMPARE(people.front().size(), 31u);
    QVERIFY(peopleOnStrip({}).empty());
}

void TestHints::keepsPeopleOnTheStripApart()
{
    // Side by side in every picture.
    const auto people = peopleOnStrip({onStrip(0, 0.3, 0.4), onStrip(0, 0.33, 0.4), onStrip(1, 0.33, 0.4), onStrip(1, 0.3, 0.4)});
    QCOMPARE(people, (std::vector<std::vector<std::size_t>>{{0, 3}, {1, 2}}));
    // Too far away, and too long ago.
    QCOMPARE(peopleOnStrip({onStrip(0, 0.3, 0.4), onStrip(1, 0.35, 0.4)}).size(), 2u);
    QCOMPARE(peopleOnStrip({onStrip(0, 0.3, 0.4), onStrip(6, 0.35, 0.4)}).size(), 2u);
    QCOMPARE(peopleOnStrip({onStrip(0, 0.3, 0.4), onStrip(60, 0.3, 0.4)}).size(), 2u);
}

void TestHints::measuresHowThePictureMoved()
{
    const auto shift = shiftBetween(groundFrom(1000, 1000), groundFrom(1300, 900));
    QVERIFY(shift);
    // The camera went to the right and up, so the ground went to the left and down.
    QVERIFY(std::abs(shift->right + 300.0 / 1920) < 0.003);
    QVERIFY(std::abs(shift->down - 100.0 / 1920) < 0.003);
}

void TestHints::plainPictureDoesNotMove()
{
    const std::vector<std::uint8_t> rgb(640 * 360 * 3, 90);
    const SmallPicture plain = smallPictureOf({.rgb = rgb.data(), .widthPx = 640, .heightPx = 360, .bytesPerLine = 640 * 3});
    const auto shift = shiftBetween(plain, plain);
    QVERIFY(shift);
    QCOMPARE(shift->right, 0.0);
    QCOMPARE(shift->down, 0.0);
}

void TestHints::otherPlaceHasNoShift()
{
    QVERIFY(!shiftBetween(groundFrom(0, 0), groundFrom(5000, 9000, 1)));
    QVERIFY(!shiftBetween(groundFrom(0, 0), SmallPicture{}));
}

void TestHints::followsTheCamera()
{
    CameraPath path;
    Look look;
    for (int i = 0; i <= 40; ++i)
        look = path.add(groundFrom(1000 + 45 * i, 1000 - 20 * i), i * 100'000);
    // Almost a whole picture away, and the errors did not add up.
    QVERIFY2(std::abs(look.right - 1800.0 / 1920) < 0.01, qPrintable(QString::number(look.right)));
    QVERIFY2(std::abs(look.down + 800.0 / 1920) < 0.01, qPrintable(QString::number(look.down)));
    QCOMPARE(look.timeUs, 4'000'000);
    QVERIFY(path.add(groundFrom(5000, 9000, 1), 4'100'000).right > kOtherPlace);
    // Nothing can be compared with water.
    const SmallPicture water{.widthPx = 96, .heightPx = 54, .gray = std::vector<std::uint8_t>(96 * 54, 90)};
    const double before = path.add(groundFrom(5000, 9000, 1), 4'200'000).right;
    QCOMPARE(path.add(water, 4'300'000).right, before + kUnknownWay);
}

void TestHints::measuresAPersonInPixels()
{
    CameraView view{
        .heightAboveHomeM = 50,
        .axes = axesOf(0, -90, 0),
        .focalPx = 4000,
        .halfWidthPx = 1920,
        .halfHeightPx = 1080,
    };
    const std::optional<GroundLook> above = lookAt(view, {0, 0});
    QVERIFY(above);
    // Shoulders of half a metre from 50 m.
    QVERIFY(std::abs(personLengthPx(*above) - 0.5 / 50 * 4000) < 0.5);

    view.axes = axesOf(0, -45, 0);
    const std::optional<GroundLook> aslant = lookAt(view, {0, 50});
    QVERIFY(aslant);
    // The same person from the side is much longer, although the camera is farther away.
    const double expected = (0.5 + 1.7) * std::sqrt(0.5) / (50 * std::sqrt(2)) * 4000;
    QVERIFY(std::abs(personLengthPx(*aslant) - expected) < 1);
}

void TestHints::judgesTheWholePicture()
{
    // Straight below the camera a person is too small for the model, near the edge not.
    CameraView view{
        .heightAboveHomeM = 50,
        .axes = axesOf(0, -90, 0),
        .focalPx = focalPxOf(50, 1280),
        .halfWidthPx = 640,
        .halfHeightPx = 360,
    };
    QVERIFY(personLengthPx(*lookAt(view, {0, 0})) < 15);
    QVERIFY(*longestPersonPx(view) > 25);
    view.heightAboveHomeM = 120;
    QVERIFY(*longestPersonPx(view) < 15);
    view.axes = axesOf(0, 60, 0); // the sky
    QVERIFY(!longestPersonPx(view));
}

void TestHints::looksSeldomAtAStillPicture()
{
    const std::vector<std::int64_t> times = timesAt(0);
    QCOMPARE(times.size(), 10U);
    QCOMPARE(times[1] - times[0], 1'000'000);
    QVERIFY(lookTimes(0, 0, [](std::int64_t) { return viewFromAbove(0); }).empty());
}

void TestHints::looksOftenInAFastFlight_data()
{
    QTest::addColumn<double>("speedMps");
    QTest::newRow("walking") << 2.0;
    QTest::newRow("survey") << 10.0;
    QTest::newRow("fast") << 25.0;
    QTest::newRow("very fast") << 50.0;
}

void TestHints::looksOftenInAFastFlight()
{
    QFETCH(const double, speedMps);
    const std::vector<std::int64_t> times = timesAt(speedMps);
    // Places that go through the whole picture.
    for (double northM = 20; northM < speedMps * 10 - 20; northM += 1)
        QVERIFY(looksAt({5, northM}, times, speedMps) >= 3);
}

void TestHints::looksOftenWhileTheCameraTurns()
{
    // It stands for 5 seconds and then turns by 90 degrees in a second.
    const std::vector<std::int64_t> times = lookTimes(0, 6'000'000, [](std::int64_t timeUs) {
        return viewFromAbove(0, std::max(0.0, timeUs / 1e6 - 5) * 90);
    });
    QCOMPARE(std::ranges::count_if(times, [](std::int64_t timeUs) { return timeUs < 5'000'000; }), 5);
    QVERIFY(std::ranges::count_if(times, [](std::int64_t timeUs) { return timeUs >= 5'000'000; }) > 1);
}

void TestHints::keepsThePaceWithoutTheCameraDirection()
{
    const auto unknown = [](std::int64_t) { return std::optional<CameraView>(); };
    QCOMPARE(lookTimes(0, 10'000'000, unknown).size(), 10U);
    // In parts it is the same.
    QCOMPARE(lookTimes(4'000'000, 10'000'000, unknown).size(), 6U);
}

QTEST_APPLESS_MAIN(TestHints)
#include "tst_hints.moc"
