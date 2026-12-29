// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/hint_places.h"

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
    void surestPlaceComesFirst();
    void measuresAPersonInPixels();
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

void TestHints::surestPlaceComesFirst()
{
    const std::vector<HintPlace> places = placesOf({sighting(0, 0, 0, 0.3), sighting(1, 100, 0, 0.8)});
    QCOMPARE(places.size(), 2u);
    QCOMPARE(places.front().best.finding.confidence, 0.8);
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

QTEST_APPLESS_MAIN(TestHints)
#include "tst_hints.moc"
