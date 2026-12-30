// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/ground_reader.h"
#include "models/map_options.h"
#include "models/track_colors.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

class TestMapOptions : public QObject
{
    Q_OBJECT

private slots:
    void tileUrlIsChecked_data();
    void tileUrlIsChecked();
    void folderWithTiles();
    void trackIsColored();
    void trackComesInShortPieces();
    void elevationFolderNeedsElevationFiles();
    void folderIsUsedInsteadOfTheInternet();
};

void TestMapOptions::tileUrlIsChecked_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<bool>("good");

    QTest::newRow("png") << "https://example.com/{z}/{x}/{y}.png" << true;
    QTest::newRow("key") << "https://example.com/map/256/{z}/{x}/{y}.jpg?key=a-b_c%2F" << true;
    QTest::newRow("own computer") << "http://127.0.0.1:8080/{z}/{x}/{y}.png" << true;
    QTest::newRow("rows first") << "https://example.com/tile/{z}/{y}/{x}" << true;
    QTest::newRow("empty") << "" << false;
    QTest::newRow("no row") << "https://example.com/{z}/{x}.png" << false;
    QTest::newRow("no scheme") << "example.com/{z}/{x}/{y}.png" << false;
    QTest::newRow("file") << "file:///C:/tiles/{z}/{x}/{y}.png" << false;
    QTest::newRow("no host") << "https:///{z}/{x}/{y}.png" << false;
    QTest::newRow("space") << "https://exam ple.com/{z}/{x}/{y}.png" << false;
}

void TestMapOptions::tileUrlIsChecked()
{
    QFETCH(QString, url);
    QFETCH(bool, good);
    QCOMPARE(MapOptions::tileUrlProblem(url).isEmpty(), good);
}

void TestMapOptions::folderWithTiles()
{
    const QTemporaryDir folder;
    const QString root = folder.filePath(QStringLiteral("карта 1"));
    const QUrl url = QUrl::fromLocalFile(root);
    QVERIFY(QDir().mkpath(root + "/notes"));
    QCOMPARE(MapOptions::tileUrlOfFolder(url), QString());

    QVERIFY(QDir().mkpath(root + "/9/465"));
    QVERIFY(QDir().mkpath(root + "/16/59922"));
    QFile tile(root + "/16/59922/39607.jpg");
    QVERIFY(tile.open(QIODevice::WriteOnly));
    tile.close();
    const QString tileUrl = MapOptions::tileUrlOfFolder(url);
    QVERIFY(tileUrl.startsWith("file:///"));
    QVERIFY(tileUrl.endsWith("%201/{z}/{x}/{y}.jpg"));
    QCOMPARE(MapOptions::tileUrlProblem(tileUrl), QString());

    MapOptions options;
    QCOMPARE(options.maximumZoom(), 19);
    options.setProperty("tileUrl", tileUrl);
    QCOMPARE(options.maximumZoom(), 16);
    options.setProperty("tileUrl", "https://example.com/{z}/{x}/{y}.png");
    QCOMPARE(options.maximumZoom(), 19);
}

void TestMapOptions::trackIsColored()
{
    FlightReplay replay;
    TrackColors colors;
    colors.setFlight(&replay);
    colors.setColorBy(TrackColors::Altitude);
    QVERIFY(colors.pieces().isEmpty());

    replay.open(QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")));
    QVERIFY(QTest::qWaitFor([&replay] { return !replay.isLoading(); }));
    QCOMPARE(colors.legend().size(), 6);
    QCOMPARE(colors.legend().first().text, "0 to 25 m");
    QCOMPARE(colors.legend().last().text, "no data"); // the lost link
    const QList<TrackPieceItem> pieces = colors.pieces();
    QVERIFY(pieces.size() > 5);
    for (qsizetype i = 1; i < pieces.size(); ++i)
        QCOMPARE(pieces[i].path.first(), pieces[i - 1].path.last());

    colors.setColorBy(TrackColors::GpsAccuracy);
    QCOMPARE(colors.legend()[4].text, "over 10 m");
}

void TestMapOptions::trackComesInShortPieces()
{
    FlightReplay replay;
    TrackColors colors;
    colors.setFlight(&replay);
    replay.open(QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")));
    QVERIFY(QTest::qWaitFor([&replay] { return !replay.isLoading(); }));
    QVERIFY(colors.legend().isEmpty());

    const QList<TrackPieceItem> pieces = colors.pieces();
    QVERIFY(pieces.size() > 1);
    QCOMPARE(pieces.first().path.first(), replay.track().first());
    for (qsizetype i = 0; i < pieces.size(); ++i) {
        QVERIFY(pieces[i].path.size() <= 500);
        QCOMPARE(pieces[i].color, pieces.first().color);
        if (i > 0)
            QCOMPARE(pieces[i].path.first(), pieces[i - 1].path.last());
    }
}

void TestMapOptions::elevationFolderNeedsElevationFiles()
{
    QTemporaryDir folder;
    const QUrl url = QUrl::fromLocalFile(folder.path());
    QVERIFY(MapOptions::elevationPathOf(url).isEmpty());
    QVERIFY(MapOptions::elevationPathOf({}).isEmpty());
    QFile file(folder.filePath(QStringLiteral("N44E020.hgt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(MapOptions::elevationPathOf(url), folder.path());
}

void TestMapOptions::folderIsUsedInsteadOfTheInternet()
{
    MapOptions options;
    QCOMPARE(options.elevationSource(), QString());
    options.setProperty("heightsFromInternet", true);
    QCOMPARE(options.elevationSource(), GroundRequest::fromInternet);
    options.setProperty("elevationFolder", "D:/heights");
    QCOMPARE(options.elevationSource(), "D:/heights");
    options.setProperty("elevationFolder", "");
    QCOMPARE(options.elevationSource(), GroundRequest::fromInternet);
}

QTEST_GUILESS_MAIN(TestMapOptions)
#include "tst_map_options.moc"
