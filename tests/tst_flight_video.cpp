// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_video.h"
#include "video_fixture.h"

#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

constexpr std::int64_t kLogStartUs = 1'778'581'800'000'000; // 12 May 2026, 10:30 UTC
constexpr int kVideoS = 8;

bool isNear(double value, double expected, double tolerance = 0.05)
{
    return std::abs(value - expected) <= tolerance;
}

// All parts of the program that have to do with it.
struct Screen {
    FlightReplay flight;
    FlightNotes notes;
    VideoPlayer player;
    FlightVideo video;

    Screen()
    {
        notes.setFlight(&flight);
        video.setPlayer(&player);
        video.setNotes(&notes);
    }

    bool open(const QUrl &file)
    {
        QSignalSpy changed(&flight, &FlightReplay::loadingChanged);
        flight.open(file);
        return QTest::qWaitFor([this] { return !flight.isLoading(); }) && flight.isLoaded();
    }
    bool add(const QUrl &file)
    {
        video.open(file);
        return QTest::qWaitFor([this] { return !player.isLoading(); }) && player.isLoaded();
    }
    int shownNumber() const { return numberOf(player.picture().toImage()); }
};

} // namespace

class TestFlightVideo : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void videoWithTelemetryIsAFlight();
    void videoWithTelemetryFindsItsPlaceInALog();
    void timeOfTheFileIsTheSecondChoice();
    void videoWithoutAnyTimeStartsWithTheFlight();
    void wrongClockIsNotBelieved();
    void shiftIsRemembered();
    void removedVideoStaysAway();
    void anotherFlightHasNoVideo();
    void videoWithoutTelemetryIsNotAFlight();
    void readingIsStoppedByAnotherFile();

private:
    QUrl file(const QString &name) const { return QUrl::fromLocalFile(m_folder.filePath(name)); }
    QString path(const QString &name) const { return m_folder.filePath(name); }

    const QUrl m_log = QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog"));
    QTemporaryDir m_folder;
};

void TestFlightVideo::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName(QStringLiteral("tst_flight_video"));
    QLocale::setDefault(QLocale::c());
    QVERIFY(writeFlightVideo(path("minute.ts"), kLogStartUs + 60'000'000, kVideoS));
    QVERIFY(writeFlightVideo(path("yesterday.ts"), kLogStartUs - 86'400'000'000, kVideoS));
    VideoWriter::Settings settings{.encoder = QStringLiteral("mpeg4")};
    QVERIFY(writeNumberedVideo(path("silent.mp4"), settings, kVideoS * 25));
    settings.creationTime = "2026-05-12T10:35:00Z";
    QVERIFY(writeNumberedVideo(path("dated.mp4"), settings, kVideoS * 25));
}

void TestFlightVideo::init()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestFlightVideo::videoWithTelemetryIsAFlight()
{
    Screen screen;
    QVERIFY(screen.open(file("minute.ts")));
    QCOMPARE(screen.flight.title(), "12 May 2026, 10:31 UTC");
    QVERIFY(isNear(screen.flight.durationS(), kVideoS, 0.25));
    QVERIFY(isNear(screen.flight.altitudeM(), 50, 0.5));

    // The file is not read again.
    const auto index = screen.flight.ownVideo().index;
    QVERIFY(index);
    QTRY_VERIFY(screen.player.isLoaded());
    QCOMPARE(screen.player.index(), index);
    QCOMPARE(screen.video.name(), "minute.ts");
    QCOMPARE(screen.video.alignment(), FlightVideo::FromTelemetry);
    QVERIFY(isNear(screen.video.startS(), 0));
    QVERIFY(isNear(screen.video.endS(), kVideoS));

    screen.flight.seek(5);
    QVERIFY(screen.video.isAtCursor());
    QTRY_COMPARE(screen.shownNumber(), 125);
    QVERIFY(isNear(screen.flight.speedMps(), 10, 0.2));
}

void TestFlightVideo::videoWithTelemetryFindsItsPlaceInALog()
{
    Screen screen;
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.video.name().isEmpty());
    QVERIFY(screen.add(file("minute.ts")));
    QCOMPARE(screen.video.alignment(), FlightVideo::FromTelemetry);
    QVERIFY(isNear(screen.video.startS(), 60));

    QVERIFY(!screen.video.isAtCursor());
    screen.flight.seek(62);
    QVERIFY(screen.video.isAtCursor());
    QTRY_VERIFY(std::abs(screen.shownNumber() - 50) <= 1);
    screen.flight.seek(60 + kVideoS + 1);
    QVERIFY(!screen.video.isAtCursor());
}

void TestFlightVideo::timeOfTheFileIsTheSecondChoice()
{
    Screen screen;
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.add(file("dated.mp4")));
    QCOMPARE(screen.video.alignment(), FlightVideo::FromFile);
    QVERIFY(isNear(screen.video.startS(), 300));
}

void TestFlightVideo::videoWithoutAnyTimeStartsWithTheFlight()
{
    Screen screen;
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.add(file("silent.mp4")));
    QCOMPARE(screen.video.alignment(), FlightVideo::Unknown);
    QCOMPARE(screen.video.startS(), 0);
}

void TestFlightVideo::wrongClockIsNotBelieved()
{
    Screen screen;
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.add(file("yesterday.ts")));
    QCOMPARE(screen.video.alignment(), FlightVideo::Unknown);
    QCOMPARE(screen.video.startS(), 0);
}

void TestFlightVideo::shiftIsRemembered()
{
    {
        Screen screen;
        QVERIFY(screen.open(m_log));
        QVERIFY(screen.add(file("silent.mp4")));
        screen.flight.seek(102);
        screen.video.setStartS(100);
        QCOMPARE(screen.video.alignment(), FlightVideo::ByHand);
        QTRY_COMPARE(screen.shownNumber(), 50);
        // The picture changes together with the shift, the cursor stays.
        screen.video.setStartS(99);
        QTRY_COMPARE(screen.shownNumber(), 75);
        QCOMPARE(screen.flight.positionS(), 102);
    }
    Screen screen;
    QVERIFY(screen.open(m_log));
    QTRY_VERIFY(screen.player.isLoaded());
    QCOMPARE(screen.video.name(), "silent.mp4");
    QCOMPARE(screen.video.alignment(), FlightVideo::ByHand);
    QCOMPARE(screen.video.startS(), 99);
    screen.video.alignAgain();
    QCOMPARE(screen.video.alignment(), FlightVideo::Unknown);
    QCOMPARE(screen.video.name(), "silent.mp4");
}

void TestFlightVideo::removedVideoStaysAway()
{
    {
        Screen screen;
        QVERIFY(screen.open(m_log));
        QVERIFY(screen.add(file("minute.ts")));
        screen.flight.seek(62);
        screen.video.close();
        QVERIFY(screen.video.name().isEmpty());
        QVERIFY(!screen.player.isLoaded());
        QVERIFY(!screen.video.isAtCursor());
    }
    Screen screen;
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.video.name().isEmpty());
}

void TestFlightVideo::anotherFlightHasNoVideo()
{
    Screen screen;
    QVERIFY(screen.open(file("minute.ts")));
    QCOMPARE(screen.video.name(), "minute.ts");
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.video.name().isEmpty());
    // Nothing can be added when there is no flight.
    Screen empty;
    empty.video.open(file("minute.ts"));
    QVERIFY(empty.video.name().isEmpty());
}

void TestFlightVideo::videoWithoutTelemetryIsNotAFlight()
{
    Screen screen;
    QVERIFY(!screen.open(file("silent.mp4")));
    QVERIFY(screen.flight.errorText().contains("no telemetry"));
}

void TestFlightVideo::readingIsStoppedByAnotherFile()
{
    Screen screen;
    screen.flight.open(file("minute.ts"));
    QVERIFY(screen.open(m_log));
    QCOMPARE(screen.flight.logName(), "survey_flight.tlog");
    QTest::qWait(100);
    QCOMPARE(screen.flight.logName(), "survey_flight.tlog");
}

QTEST_GUILESS_MAIN(TestFlightVideo)
#include "tst_flight_video.moc"
