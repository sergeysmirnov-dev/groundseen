// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "elevation_file.h"
#include "models/ground_reader.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

using namespace groundseen;

namespace {

constexpr GeoPoint kHome{44.5, 20.5};
constexpr ElevationSquare kSquare{.southDeg = 44, .westDeg = 20};

GroundRequest requestAt(const QString &folder, const GeoPoint &home = kHome)
{
    return {.folder = folder,
            .frame = LocalFrame(home),
            .southWest = {-300, -300},
            .northEast = {300, 300},
            .takeoff = home};
}

// 200 m above the sea at the takeoff point and one metre more every 10 m to the north.
double hillside(const GeoPoint &place)
{
    return 200 + (place.latitudeDeg - kHome.latitudeDeg) * 111'195 / 10;
}

} // namespace

class TestGroundReader : public QObject
{
    Q_OBJECT

private slots:
    void heightsAreCountedFromTheTakeoffPoint();
    void heightAboveTheSeaReplacesAnUnknownTakeoffPoint();
    void missingFileIsNamed();
    void missingNeighbourIsNoProblem();
    void flightOverTwoFilesNeedsBoth();
    void holesAreFilledFromTheirNeighbours();
    void onlyTheLastRequestIsAnswered();
};

void TestGroundReader::heightsAreCountedFromTheTakeoffPoint()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, hillside));
    const GroundResult result = readGround(requestAt(folder.path()));
    QVERIFY(result.missingFile.isEmpty());
    QVERIFY(!result.ground->isFlat());
    // The files have whole metres, and the points are 90 m apart.
    QVERIFY(std::abs(result.ground->heightM({0, 0})) < 1);
    QVERIFY(std::abs(result.ground->heightM({100, 1000}) - 100) < 1.5);
    QVERIFY(std::abs(result.ground->heightM({-250, -300}) + 30) < 1.5);
}

void TestGroundReader::heightAboveTheSeaReplacesAnUnknownTakeoffPoint()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, hillside));
    GroundRequest request = requestAt(folder.path());
    request.takeoff.reset();
    request.homeAboveSeaM = 150;
    QVERIFY(std::abs(readGround(request).ground->heightM({0, 0}) - 50) < 1);
}

void TestGroundReader::missingFileIsNamed()
{
    QTemporaryDir folder;
    const GroundResult result = readGround(requestAt(folder.path()));
    QCOMPARE(result.missingFile, QStringLiteral("N44E020.hgt"));
    QVERIFY(result.ground->isFlat());

    // A file of a wrong size is as good as none.
    QFile broken(folder.filePath(QStringLiteral("N44E020.hgt")));
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("not heights");
    broken.close();
    QCOMPARE(readGround(requestAt(folder.path())).missingFile, QStringLiteral("N44E020.hgt"));
}

void TestGroundReader::missingNeighbourIsNoProblem()
{
    // The border is 1 km to the south: the flight stays here, only the camera could look over.
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, [](const GeoPoint &) { return 300; }));
    const GroundResult result = readGround(requestAt(folder.path(), {44.009, 20.5}));
    QVERIFY(result.missingFile.isEmpty());
    QVERIFY(!result.ground->isFlat());
    QCOMPARE(result.ground->heightM({0, -1500}), 0.0);
}

void TestGroundReader::flightOverTwoFilesNeedsBoth()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, [](const GeoPoint &) { return 300; }));
    const GroundRequest request = requestAt(folder.path(), {44.001, 20.5});
    QCOMPARE(readGround(request).missingFile, QStringLiteral("N43E020.hgt"));

    QVERIFY(writeElevationFile(folder.path(), {.southDeg = 43, .westDeg = 20}, [](const GeoPoint &) { return 280; }));
    const GroundResult result = readGround(request);
    QVERIFY(result.missingFile.isEmpty());
    QCOMPARE(result.ground->heightM({0, 0}), 0.0);
    QCOMPARE(result.ground->heightM({0, -300}), -20.0);
}

void TestGroundReader::holesAreFilledFromTheirNeighbours()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, [](const GeoPoint &place) {
        const bool isHole = std::abs(place.latitudeDeg - 44.502) < 0.001 && std::abs(place.longitudeDeg - 20.5) < 0.001;
        return isHole ? -32768 : 250;
    }));
    const GroundResult result = readGround(requestAt(folder.path()));
    QVERIFY(result.missingFile.isEmpty());
    QCOMPARE(result.ground->heightM({0, 222}), 0.0);
    QCOMPARE(result.ground->lowestM(), 0.0);
}

void TestGroundReader::onlyTheLastRequestIsAnswered()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, hillside));
    GroundReader reader;
    QList<bool> flat;
    connect(&reader, &GroundReader::finished, this,
            [&flat](const GroundResult &result) { flat.append(result.ground->isFlat()); });
    reader.request(requestAt(QStringLiteral("no such folder")));
    reader.request(requestAt(folder.path()));
    QTRY_COMPARE(flat.size(), 1);
    QTest::qWait(50);
    QCOMPARE(flat, QList<bool>{false});
}

QTEST_GUILESS_MAIN(TestGroundReader)
#include "tst_ground_reader.moc"
