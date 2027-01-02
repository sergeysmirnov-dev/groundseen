// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/camera_path.h"
#include "hints/hint_book.h"
#include "hints/look_times.h"
#include "hints/person_size.h"
#include "hints/picture_shift.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <optional>

using namespace groundseen;

namespace {

Finding finding(double left, double top, double sizePx, double confidence)
{
    return {.box = {left, top, left + sizePx, top + sizePx}, .confidence = confidence};
}

// A finding whose place on the ground is known. On the strip nothing is joined.
struct Placed {
    double timeS = 0;
    double eastM = 0;
    double northM = 0;
};

PictureBox boxAt(double left, double top, double size = 0.02)
{
    return {left, top, left + size, top + size};
}

using Numbers = std::vector<std::size_t>;
using Groups = std::vector<Numbers>;

// The numbers of the hints. Findings of the same time that follow each other are in one picture.
Numbers hintsOf(HintBook &book, const std::vector<Placed> &findings)
{
    Numbers hints;
    for (std::size_t next = 0; next < findings.size();) {
        const double timeS = findings[next].timeS;
        std::vector<Sighting> picture;
        for (; next < findings.size() && findings[next].timeS == timeS; ++next) {
            picture.push_back({.place = GroundPoint{findings[next].eastM, findings[next].northM},
                               .onStrip = boxAt(double(next) * 100, timeS * 100)});
        }
        for (const HintBook::Numbers &numbers : book.add(0, std::int64_t(timeS * 1e6), picture))
            hints.push_back(numbers.hint);
    }
    return hints;
}

Numbers hintsOf(const std::vector<Placed> &findings)
{
    HintBook book;
    return hintsOf(book, findings);
}

Groups groupsOf(const HintBook &book)
{
    Groups groups;
    for (const HintBook::Group &group : book.groups())
        groups.push_back(group.hints);
    return groups;
}

bool startsWith(const Numbers &all, const Numbers &beginning)
{
    return all.size() >= beginning.size() && std::equal(beginning.begin(), beginning.end(), all.begin());
}

struct StripPicture {
    double timeS = 0;
    std::vector<PictureBox> boxes;
};

// Pictures of a camera that looks nobody knows where. Without places every track is a hint.
Numbers tracksOf(const std::vector<StripPicture> &pictures)
{
    HintBook book;
    Numbers tracks;
    for (const StripPicture &picture : pictures) {
        std::vector<Sighting> sightings;
        for (const PictureBox &box : picture.boxes)
            sightings.push_back({.onStrip = box});
        for (const HintBook::Numbers &numbers : book.add(0, std::int64_t(picture.timeS * 1e6), sightings)) {
            if (numbers.hint != numbers.track)
                return {};
            tracks.push_back(numbers.track);
        }
    }
    return tracks;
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
    void olderPicturesJoinWhatIsThere();
    void crowdIsOneGroup();
    void groupsOnlyGrow();
    void aGroupIsNotEndless();
    void groupsWithoutPlacesByTime();
    void losesNobodyWithoutAPlace();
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
    HintBook book;
    QCOMPARE(hintsOf(book, {{10, 0, 0}, {10.5, 2, 1}, {11, -1, 1}}), (Numbers{0, 0, 0}));
    QCOMPARE(book.hints().front().range, (TimeRange{10'000'000, 11'000'000}));
    QCOMPARE(book.hints().front().place->eastM, 0.0);
}

void TestHints::followsAWalkingPerson()
{
    std::vector<Placed> findings;
    for (int second = 0; second <= 60; ++second)
        findings.push_back({double(second), second * 1.4, 0});
    QCOMPARE(hintsOf(findings), Numbers(61, 0));
}

void TestHints::keepsTwoPeopleOfOnePictureApart()
{
    std::vector<Placed> findings;
    for (int second = 0; second < 5; ++second) {
        findings.push_back({double(second), 0, 0});
        findings.push_back({double(second), 2, 0});
    }
    QCOMPARE(hintsOf(findings), (Numbers{0, 1, 0, 1, 0, 1, 0, 1, 0, 1}));
}

void TestHints::startsANewPlaceFarAway()
{
    QCOMPARE(hintsOf({{0, 0, 0}, {1, 20, 0}}), (Numbers{0, 1}));
    // Even after a long time not everybody around is the same person.
    QCOMPARE(hintsOf({{0, 0, 0}, {600, 40, 0}}), (Numbers{0, 1}));
}

void TestHints::walkerStaysOnePlace()
{
    // Straight through the takeoff point, 150 m in all, while many others stand far away.
    std::vector<Placed> findings;
    for (int second = -50; second <= 50; ++second) {
        findings.push_back({double(second), second * 1.5, -second * 1.5});
        findings.push_back({double(second), 1000.0 + second * 40, 500});
    }
    const Numbers hints = hintsOf(findings);
    QCOMPARE(std::ranges::max(hints), 101u);
    QCOMPARE(std::ranges::count(hints, 0u), 101);
}

// After a live flight the pictures that were left out are searched, the newest first.
void TestHints::olderPicturesJoinWhatIsThere()
{
    HintBook book;
    QCOMPARE(hintsOf(book, {{0, 0, 0}, {0, 60, 0}, {10, 12, 0}, {20, 24, 0}}), (Numbers{0, 1, 0, 0}));
    const Groups before = groupsOf(book);
    QCOMPARE(hintsOf(book, {{15, 18, 0}, {5, 6, 0}, {5, 61, 0}, {5, 200, 0}}), (Numbers{0, 0, 1, 2}));
    const Groups after = groupsOf(book);
    QCOMPARE(after.size(), before.size() + 1);
    QVERIFY(std::equal(before.begin(), before.end(), after.begin()));
}

void TestHints::crowdIsOneGroup()
{
    // One person stands apart. Later the drone comes back, and two more people are in the crowd.
    HintBook book;
    hintsOf(book, {{0, 0, 0}, {0, 12, 0}, {1, 80, 0}, {2, 22, 0}, {2, 0, 20}});
    hintsOf(book, {{300, 7, 10}, {300, 0, 0}, {300, 12, 0}, {300, 22, 0}, {300, 0, 20}, {300, 6, 9}});
    QCOMPARE(groupsOf(book), (Groups{{0, 1, 3, 4, 5, 6}, {2}}));
}

void TestHints::groupsOnlyGrow()
{
    // People stand all along a road, and the drone follows it. Every second picture comes later.
    std::vector<Placed> findings;
    for (int i = 0; i < 100; i += 2)
        findings.push_back({double(i), i * 7.0, 0});
    for (int i = 99; i > 0; i -= 2)
        findings.push_back({double(i), i * 7.0, 4});
    HintBook book;
    Groups before;
    for (const Placed &found : findings) {
        hintsOf(book, {found});
        const Groups now = groupsOf(book);
        QVERIFY(now.size() >= before.size());
        for (std::size_t i = 0; i < before.size(); ++i)
            QVERIFY(startsWith(now[i], before[i]));
        before = now;
    }
    QVERIFY(before.size() > 5);
}

void TestHints::aGroupIsNotEndless()
{
    std::vector<Placed> findings;
    for (int i = 0; i < 100; ++i)
        findings.push_back({0, double(i % 10), double(i / 10)});
    HintBook book;
    hintsOf(book, findings);
    const Groups groups = groupsOf(book);
    QCOMPARE(groups.size(), 3u);
    QCOMPARE(groups[0].size(), 40u);
    QCOMPARE(groups[2].size(), 20u);
}

void TestHints::groupsWithoutPlacesByTime()
{
    HintBook book;
    const auto add = [&book](double timeS, const std::optional<GroundPoint> &place = {}) {
        const Sighting sighting{.place = place, .onStrip = boxAt(timeS * 100, 0)};
        book.add(0, std::int64_t(timeS * 1e6), {&sighting, 1});
    };
    add(0);
    add(0.5, GroundPoint{0, 0});
    for (const double timeS : {1.0, 2.0, 3.0, 15.0})
        add(timeS);
    QCOMPARE(groupsOf(book), (Groups{{0, 2, 3, 4}, {1}, {5}}));
}

// The camera angle is not known for a moment.
void TestHints::losesNobodyWithoutAPlace()
{
    HintBook book;
    for (int second = 0; second < 3; ++second) {
        const Sighting sighting{.place = second == 1 ? std::nullopt : std::optional(GroundPoint{0, 0}),
                                .onStrip = boxAt(0, 0)};
        QCOMPARE(book.add(0, second * 1'000'000, {&sighting, 1}).front().hint, 0u);
    }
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
    std::vector<StripPicture> pictures;
    for (int second = 0; second <= 30; ++second)
        pictures.push_back({double(second), {boxAt(0.3 + second * 0.02, 0.4)}});
    QCOMPARE(tracksOf(pictures), Numbers(31, 0));
}

void TestHints::keepsPeopleOnTheStripApart()
{
    // Side by side in every picture.
    const PictureBox one = boxAt(0.3, 0.4);
    QCOMPARE(tracksOf({{0, {one, boxAt(0.33, 0.4)}}, {1, {boxAt(0.33, 0.4), one}}}), (Numbers{0, 1, 1, 0}));
    // Too far away, and too long ago.
    QCOMPARE(tracksOf({{0, {one}}, {1, {boxAt(0.35, 0.4)}}}), (Numbers{0, 1}));
    QCOMPARE(tracksOf({{0, {one}}, {6, {boxAt(0.35, 0.4)}}}), (Numbers{0, 1}));
    QCOMPARE(tracksOf({{0, {one}}, {60, {one}}}), (Numbers{0, 1}));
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
