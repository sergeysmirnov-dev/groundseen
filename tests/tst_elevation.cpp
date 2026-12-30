// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/elevation.h"
#include "core/ground.h"

#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

constexpr int kSide = 1201;
constexpr ElevationSquare kSquare{.southDeg = 44, .westDeg = 20};

// Height of each point by its row from the north and its column from the west.
template <typename HeightAt>
std::vector<std::uint8_t> fileWith(HeightAt heightAt)
{
    std::vector<std::uint8_t> file;
    for (int row = 0; row < kSide; ++row) {
        for (int column = 0; column < kSide; ++column) {
            const auto height = std::uint16_t(std::int16_t(heightAt(row, column)));
            file.push_back(std::uint8_t(height >> 8));
            file.push_back(std::uint8_t(height & 0xff));
        }
    }
    return file;
}

} // namespace

class TestElevation : public QObject
{
    Q_OBJECT

private slots:
    void readsTheColorsOfAPicture();
    void fileIsNamedAfterItsCorner();
    void rowsGoFromNorthToSouth();
    void heightBetweenPointsIsCalculated();
    void heightMayBeBelowTheSea();
    void holeHasNoHeight();
    void otherSizesAreRefused();
    void groundWithoutDataIsFlat();
    void groundIsReadBetweenItsPoints();
    void groundGoesOnBeyondItsEdge();
};

void TestElevation::fileIsNamedAfterItsCorner()
{
    QCOMPARE(elevationFileName(squareOf({44.8, 20.4})), std::string("N44E020.hgt"));
    // The corner is the south-western one also below zero.
    QCOMPARE(elevationFileName(squareOf({-35.36, 149.16})), std::string("S36E149.hgt"));
    QCOMPARE(elevationFileName(squareOf({-0.5, -0.5})), std::string("S01W001.hgt"));
}

void TestElevation::rowsGoFromNorthToSouth()
{
    const auto tile = ElevationTile::parse(kSquare, fileWith([](int row, int column) { return row + 2 * column; }));
    QVERIFY(tile.has_value());
    QCOMPARE(tile->heightM({45, 20}), 0.0);
    QCOMPARE(tile->heightM({44, 20}), 1200.0);
    QCOMPARE(tile->heightM({45, 21}), 2400.0);
    QVERIFY(!tile->heightM({45.01, 20.5}));
    QVERIFY(!tile->heightM({44.5, 19.99}));
}

void TestElevation::heightBetweenPointsIsCalculated()
{
    const auto tile = ElevationTile::parse(kSquare, fileWith([](int row, int) { return row == 600 ? 100 : 200; }));
    const double stepDeg = 1.0 / 1200;
    QVERIFY(std::abs(*tile->heightM({44.5, 20.3}) - 100) < 0.01);
    QVERIFY(std::abs(*tile->heightM({44.5 + stepDeg / 4, 20.3}) - 125) < 0.01);
}

void TestElevation::heightMayBeBelowTheSea()
{
    const auto tile = ElevationTile::parse(kSquare, fileWith([](int, int) { return -5; }));
    QCOMPARE(tile->heightM({44.5, 20.5}), -5.0);
}

void TestElevation::holeHasNoHeight()
{
    const auto tile = ElevationTile::parse(
        kSquare, fileWith([](int row, int column) { return row == 600 && column == 600 ? -32768 : 10; }));
    QVERIFY(!tile->heightM({44.5, 20.5}));
    QCOMPARE(tile->heightM({44.6, 20.5}), 10.0);
}

void TestElevation::otherSizesAreRefused()
{
    std::vector<std::uint8_t> file = fileWith([](int, int) { return 10; });
    file.pop_back();
    QVERIFY(!ElevationTile::parse(kSquare, file));
    QVERIFY(!ElevationTile::parse(kSquare, {}));
}

void TestElevation::groundWithoutDataIsFlat()
{
    const Ground ground;
    QVERIFY(ground.isFlat());
    QCOMPARE(ground.heightM({500, -500}), 0.0);
}

void TestElevation::groundIsReadBetweenItsPoints()
{
    // 3 columns and 2 rows, 10 m apart.
    const Ground ground({100, 200}, 10, 3, {0, 10, 20, 40, 50, 60});
    QCOMPARE(ground.heightM({100, 200}), 0.0);
    QCOMPARE(ground.heightM({120, 210}), 60.0);
    QCOMPARE(ground.heightM({105, 200}), 5.0);
    QCOMPARE(ground.heightM({105, 205}), 25.0);
    QCOMPARE(ground.lowestM(), 0.0);
    QCOMPARE(ground.highestM(), 60.0);
}

void TestElevation::groundGoesOnBeyondItsEdge()
{
    const Ground ground({100, 200}, 10, 3, {0, 10, 20, 40, 50, 60});
    QCOMPARE(ground.heightM({-1000, -1000}), 0.0);
    QCOMPARE(ground.heightM({1000, 1000}), 60.0);
}

void TestElevation::readsTheColorsOfAPicture()
{
    QCOMPARE(heightOfColorM(128, 0, 0), 0);
    QCOMPARE(heightOfColorM(130, 122, 128), 634.5);
    QCOMPARE(heightOfColorM(127, 246, 0), -10);

    // Checked with the squares of a usual web map: Canberra is in 12/3745/2478.
    const MapPoint canberra = heightPointOf({-35.3633, 149.1652});
    QCOMPARE(int(canberra.column) / kHeightPictureSide, 3745);
    QCOMPARE(int(canberra.row) / kHeightPictureSide, 2478);
    const MapPoint middle = heightPointOf({0, 0});
    QCOMPARE(middle.column, 2048 * 256.0);
    QVERIFY(std::abs(middle.row - 2048 * 256) < 1e-6);
}

QTEST_APPLESS_MAIN(TestElevation)
#include "tst_elevation.moc"
