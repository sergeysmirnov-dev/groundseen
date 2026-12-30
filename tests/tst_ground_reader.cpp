// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/elevation.h"
#include "elevation_file.h"
#include "models/ground_reader.h"

#include <QDir>
#include <QImage>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <cmath>
#include <numbers>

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
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void heightsAreCountedFromTheTakeoffPoint();
    void heightAboveTheSeaReplacesAnUnknownTakeoffPoint();
    void missingFileIsNamed();
    void missingNeighbourIsNoProblem();
    void flightOverTwoFilesNeedsBoth();
    void holesAreFilledFromTheirNeighbours();
    void onlyTheLastRequestIsAnswered();
    void picturesAreLoadedOnce();
    void failedLoadingIsReported();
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

namespace {

// All pictures around home, as the server would have them.
void writePictures(const QString &folder)
{
    const MapPoint home = heightPointOf(kHome);
    const int column = int(home.column) / kHeightPictureSide;
    const int row = int(home.row) / kHeightPictureSide;
    for (int x = column - 1; x <= column + 1; ++x) {
        for (int y = row - 1; y <= row + 1; ++y) {
            QImage picture(kHeightPictureSide, kHeightPictureSide, QImage::Format_RGB888);
            for (int i = 0; i < kHeightPictureSide; ++i) {
                // 200 m at home and a metre more with every point to the north.
                const double heightM = 200 + home.row - (y * kHeightPictureSide + i) + 32'768;
                const QColor color(int(heightM) / 256, int(heightM) % 256, int((heightM - std::floor(heightM)) * 256));
                for (int k = 0; k < kHeightPictureSide; ++k)
                    picture.setPixelColor(k, i, color);
            }
            QDir().mkpath(QStringLiteral("%1/%2").arg(folder).arg(x));
            picture.save(QStringLiteral("%1/%2/%3.png").arg(folder).arg(x).arg(y));
        }
    }
}

} // namespace

void TestGroundReader::picturesAreLoadedOnce()
{
    QDir(HeightPictures::folder()).removeRecursively();
    QTemporaryDir server;
    writePictures(server.path());
    HeightDownload::address = QUrl::fromLocalFile(server.path()).toString() + QStringLiteral("/%2/%3.png?%1");

    QList<GroundResult> results;
    GroundReader reader;
    connect(&reader, &GroundReader::finished, this, [&results](const GroundResult &result) { results.append(result); });
    reader.request(requestAt(GroundRequest::fromInternet));
    QTRY_COMPARE(results.size(), 2);
    QVERIFY(results[0].loading);
    QVERIFY(results[0].ground->isFlat());
    QVERIFY(!results[1].loading);
    QVERIFY(!results[1].notLoaded);
    const Ground &ground = *results[1].ground;
    QVERIFY(std::abs(ground.heightM({0, 0})) < 0.5);
    // A point of the map is 27.3 m here.
    const double pointM = 40'075'017 * std::cos(kHome.latitudeDeg * std::numbers::pi / 180) / (256 * 4096);
    QVERIFY(std::abs(ground.heightM({200, 1000}) - 1000 / pointM) < 1);
    QVERIFY(std::abs(ground.heightM({-1500, -1000}) + 1000 / pointM) < 1);

    // Everything is there now, also without the server.
    HeightDownload::address = QStringLiteral("file:///nothing/%1/%2/%3");
    reader.request(requestAt(GroundRequest::fromInternet));
    QTRY_COMPARE(results.size(), 3);
    QVERIFY(!results[2].loading);
    QVERIFY(!results[2].ground->isFlat());
}

void TestGroundReader::failedLoadingIsReported()
{
    QDir(HeightPictures::folder()).removeRecursively();
    HeightDownload::address = QStringLiteral("file:///nothing/%1/%2/%3");
    QList<GroundResult> results;
    GroundReader reader;
    connect(&reader, &GroundReader::finished, this, [&results](const GroundResult &result) { results.append(result); });
    reader.request(requestAt(GroundRequest::fromInternet));
    QTRY_COMPARE(results.size(), 2);
    QVERIFY(results[0].loading);
    QVERIFY(results[1].notLoaded);
    QVERIFY(results[1].ground->isFlat());
    QTest::qWait(100);
    QCOMPARE(results.size(), 2); // it does not try again and again
}

QTEST_GUILESS_MAIN(TestGroundReader)
#include "tst_ground_reader.moc"
