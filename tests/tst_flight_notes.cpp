// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_notes.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QString kSurveyFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");
const QList<QGeoCoordinate> kSite{{-35.3633, 149.1652}, {-35.3633, 149.1662}, {-35.3643, 149.1652}};

bool openAndWait(FlightReplay &replay, const QString &path)
{
    replay.open(QUrl::fromLocalFile(path));
    return QTest::qWaitFor([&replay] { return !replay.isLoading(); });
}

QDir notesFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/flights");
}

} // namespace

class TestFlightNotes : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void notesComeBackWithTheFlight();
    void renamedFlightKeepsNotes();
    void otherFlightHasItsOwnNotes();
    void nothingIsSavedWithoutAFlight();
    void brokenFileIsKeptAside();
    void siteNeedsThreeCorners();
    void markersAreSortedAndSaved();
    void markersCanBeChangedAndRemoved();
};

void TestFlightNotes::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestFlightNotes-") + QDir(QCoreApplication::applicationDirPath()).dirName());
}

void TestFlightNotes::cleanupTestCase()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestFlightNotes::init()
{
    QDir folder = notesFolder();
    for (const QString &name : folder.entryList(QDir::Files))
        QVERIFY(folder.remove(name));
}

void TestFlightNotes::notesComeBackWithTheFlight()
{
    {
        FlightReplay replay;
        FlightNotes notes;
        notes.setFlight(&replay);
        QVERIFY(openAndWait(replay, kSurveyFlight));
        QVERIFY(notes.site().isEmpty());
        notes.setSite(kSite);
        notes.setCameraDirection(FlightNotes::StraightDown);
        notes.setFilming(FlightNotes::WholeFlight);
        QCOMPARE(notes.errorText(), QString());
    }
    FlightReplay replay;
    FlightNotes notes;
    notes.setFlight(&replay);
    QVERIFY(openAndWait(replay, kSurveyFlight));
    QCOMPARE(notes.site(), kSite);
    QCOMPARE(notes.cameraDirection(), FlightNotes::StraightDown);
    QCOMPARE(notes.filming(), FlightNotes::WholeFlight);
}

void TestFlightNotes::renamedFlightKeepsNotes()
{
    QTemporaryDir folder;
    const QString copy = folder.filePath("renamed.tlog");
    QVERIFY(QFile::copy(kSurveyFlight, copy));
    FlightReplay replay;
    FlightNotes notes;
    notes.setFlight(&replay);
    QVERIFY(openAndWait(replay, kSurveyFlight));
    notes.setSite(kSite);
    QVERIFY(openAndWait(replay, copy));
    QCOMPARE(notes.site(), kSite);
}

void TestFlightNotes::otherFlightHasItsOwnNotes()
{
    QTemporaryDir folder;
    QFile original(kSurveyFlight);
    QVERIFY(original.open(QIODevice::ReadOnly));
    QFile later(folder.filePath("later.tlog"));
    QVERIFY(later.open(QIODevice::WriteOnly));
    later.write(original.readAll().sliced(100'000));
    later.close();

    FlightReplay replay;
    FlightNotes notes;
    notes.setFlight(&replay);
    QVERIFY(openAndWait(replay, kSurveyFlight));
    notes.setSite(kSite);
    QVERIFY(openAndWait(replay, later.fileName()));
    QVERIFY(notes.site().isEmpty());
    QVERIFY(openAndWait(replay, kSurveyFlight));
    QCOMPARE(notes.site(), kSite);
}

void TestFlightNotes::nothingIsSavedWithoutAFlight()
{
    FlightReplay replay;
    FlightNotes notes;
    notes.setSite(kSite);
    notes.setFlight(&replay);
    notes.setSite(kSite);
    QVERIFY(notesFolder().isEmpty());
}

void TestFlightNotes::brokenFileIsKeptAside()
{
    FlightReplay replay;
    FlightNotes notes;
    notes.setFlight(&replay);
    QVERIFY(openAndWait(replay, kSurveyFlight));
    notes.setSite(kSite);
    const QStringList names = notesFolder().entryList(QDir::Files);
    QCOMPARE(names.size(), 1);

    QFile file(notesFolder().filePath(names.first()));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{\"site\": [[1, 2], [3");
    file.close();
    QVERIFY(openAndWait(replay, kSurveyFlight));
    QVERIFY(notes.site().isEmpty());
    QVERIFY(!notes.errorText().isEmpty());
    QCOMPARE(notesFolder().entryList(QDir::Files), QStringList{names.first() + ".broken"});
}

void TestFlightNotes::siteNeedsThreeCorners()
{
    FlightNotes notes;
    notes.setSite(kSite.first(2));
    QVERIFY(notes.site().isEmpty());
}

void TestFlightNotes::markersAreSortedAndSaved()
{
    {
        FlightReplay replay;
        FlightNotes notes;
        notes.setFlight(&replay);
        QVERIFY(openAndWait(replay, kSurveyFlight));
        notes.addMarker(kSite[1], 300, "Later", "", FlightNotes::Clue);
        notes.addMarker(kSite[0], 60.5, "  Крыша ", "Line 1\nLine 2");
        notes.addMarker(QGeoCoordinate(), 60, "No place", "");
        notes.addMarker(kSite[0], qQNaN(), "No time", "");
    }
    FlightReplay replay;
    FlightNotes notes;
    notes.setFlight(&replay);
    QVERIFY(openAndWait(replay, kSurveyFlight));
    const QList<MarkerItem> markers = notes.markers();
    QCOMPARE(markers.size(), 2);
    QCOMPARE(markers[0].name, "Крыша");
    QCOMPARE(markers[0].note, "Line 1\nLine 2");
    QCOMPARE(markers[0].timeS, 60.5);
    QCOMPARE(markers[0].coordinate, kSite[0]);
    QCOMPARE(markers[0].kind, int(FlightNotes::Place));
    QCOMPARE(markers[1].name, "Later");
    QCOMPARE(markers[1].kind, int(FlightNotes::Clue));
}

void TestFlightNotes::markersCanBeChangedAndRemoved()
{
    FlightNotes notes;
    notes.addMarker(kSite[0], 1, "A", "");
    notes.addMarker(kSite[1], 2, "B", "");
    notes.changeMarker(1, "C", "note");
    notes.changeMarker(5, "D", "");
    notes.removeMarker(-1);
    notes.removeMarker(0);
    QCOMPARE(notes.markers().size(), 1);
    QCOMPARE(notes.markers().first().name, "C");
    QCOMPARE(notes.markers().first().note, "note");
}

QTEST_GUILESS_MAIN(TestFlightNotes)
#include "tst_flight_notes.moc"
