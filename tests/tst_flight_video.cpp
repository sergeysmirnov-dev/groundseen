// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "camera_stand_in.h"
#include "models/flight_video.h"
#include "models/watched_video.h"
#include "video_fixture.h"

#include <QDateTime>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <cmath>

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
        return QTest::qWaitFor([this] { return !video.isReading() && !player.isLoading(); }) && player.isLoaded();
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
    void theCursorChoosesTheVideo();
    void severalVideosComeBack();
    void playedPartsAreWatched();
    void damagedVideoDoesNotStopTheOthers();
    void opensAVideoWithoutTelemetry();
    void readingIsStoppedByAnotherFile();
    void subtitlesNextToTheVideo();
    void cameraIsPartOfALiveFlight();
    void liveVideoCountsAsWatchedAtOnce();
    void cameraMayBeThereBeforeTheDrone();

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

void TestFlightVideo::theCursorChoosesTheVideo()
{
    Screen screen;
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.add(file("minute.ts"))); // from 60 s
    QVERIFY(screen.add(file("dated.mp4"))); // from 300 s
    QCOMPARE(screen.video.names(), (QStringList{"minute.ts", "dated.mp4"}));
    QCOMPARE(screen.video.currentIndex(), 1);
    QCOMPARE(screen.video.spans().size(), 2);
    QCOMPARE(screen.video.tracks().size(), 2);
    const QList<QGeoCoordinate> path = screen.video.tracks().first().path;
    QVERIFY(path.first().distanceTo(path.last()) > 15);

    screen.flight.seek(62);
    QCOMPARE(screen.video.currentIndex(), 0);
    QTRY_VERIFY(screen.video.isAtCursor());
    QTRY_VERIFY(std::abs(screen.shownNumber() - 50) <= 1);
    // Between the videos the last one stays.
    screen.flight.seek(200);
    QCOMPARE(screen.video.currentIndex(), 0);
    QVERIFY(!screen.video.isAtCursor());
    screen.flight.seek(304);
    QCOMPARE(screen.video.name(), "dated.mp4");
    QTRY_VERIFY(std::abs(screen.shownNumber() - 100) <= 1);

    // The same choice from the other side.
    screen.video.setCurrentIndex(0);
    QVERIFY(isNear(screen.flight.positionS(), 60));
    QTRY_VERIFY(screen.video.isAtCursor());

    // Two cameras at once: the chosen one stays while it has a picture.
    screen.video.setStartS(299);
    screen.flight.seek(302);
    QCOMPARE(screen.video.name(), "minute.ts");
    screen.flight.seek(307.5);
    QCOMPARE(screen.video.name(), "dated.mp4");

    screen.video.close();
    QCOMPARE(screen.video.names(), QStringList{"minute.ts"});
    QCOMPARE(screen.video.currentIndex(), 0);
}

void TestFlightVideo::playedPartsAreWatched()
{
    Screen screen;
    WatchedVideo watched;
    watched.setVideo(&screen.video);
    QVERIFY(screen.open(m_log));
    QVERIFY(screen.add(file("minute.ts"))); // from 60 s to 68 s
    screen.flight.seek(62);
    QTRY_VERIFY(screen.video.isAtCursor());
    QCOMPARE(watched.part(), 0.0); // a single picture is not enough

    const auto play = [&screen](double seconds) {
        screen.flight.togglePlaying();
        for (double elapsedS = 0; elapsedS < seconds; elapsedS += 0.1)
            screen.flight.advance(0.1);
        screen.flight.togglePlaying();
        QTest::qWait(20);
    };
    play(1.5);
    const double untilS = screen.flight.positionS();
    QCOMPARE(watched.spans().size(), 1);
    QVERIFY(isNear(watched.spans().first().startS, 62, 0.15));
    QVERIFY(isNear(watched.spans().first().endS, untilS, 0.1));
    QVERIFY(isNear(watched.part(), (untilS - 62) / kVideoS, 0.03));

    // Too fast to see anything, or not on the screen.
    screen.flight.seek(65);
    screen.flight.setPlaybackSpeed(5);
    play(0.3);
    screen.flight.setPlaybackSpeed(1);
    watched.setProperty("onScreen", false);
    play(0.5);
    QCOMPARE(watched.spans().size(), 1);

    screen.flight.seek(62.5);
    watched.showNext();
    QVERIFY(isNear(screen.flight.positionS(), untilS, 0.1));
    watched.showNext(); // after the last one the first one again
    QVERIFY(isNear(screen.flight.positionS(), 60, 0.1));

    // It moves together with the video and comes back with the flight.
    screen.video.setStartS(100);
    QCOMPARE(watched.spans().size(), 1);
    QVERIFY(isNear(watched.spans().first().startS, 102, 0.15));
    Screen next;
    WatchedVideo again;
    again.setVideo(&next.video);
    QVERIFY(next.open(m_log));
    QTRY_COMPARE(again.spans(), watched.spans());

    // It can be watched from the beginning, also after the next start.
    next.flight.seek(102);
    again.clear();
    QVERIFY(again.spans().isEmpty());
    QCOMPARE(again.part(), 0.0);
    Screen last;
    WatchedVideo cleared;
    cleared.setVideo(&last.video);
    QVERIFY(last.open(m_log));
    QTRY_COMPARE(last.video.names().size(), 1);
    QVERIFY(cleared.spans().isEmpty());
}

void TestFlightVideo::severalVideosComeBack()
{
    {
        Screen screen;
        QVERIFY(screen.open(m_log));
        QVERIFY(screen.add(file("silent.mp4")));
        screen.video.setStartS(100);
        QVERIFY(screen.add(file("minute.ts")));
        QVERIFY(screen.add(file("minute.ts"))); // not twice
        QCOMPARE(screen.video.names().size(), 2);
    }
    Screen screen;
    QVERIFY(screen.open(m_log));
    // Known before the files have been read again.
    QCOMPARE(screen.notes.videos().size(), 2);
    QCOMPARE(screen.video.spans().size(), 2);
    QCOMPARE(screen.notes.videos()[0].startS, 100);
    QVERIFY(isNear(screen.notes.videos()[1].endS, 60 + kVideoS));
    QTRY_COMPARE(screen.video.spans().size(), 2);
    QCOMPARE(screen.video.spans()[0].startS, 100);
    QVERIFY(isNear(screen.video.spans()[1].startS, 60));
}

void TestFlightVideo::damagedVideoDoesNotStopTheOthers()
{
    QFile damaged(path("damaged.mp4"));
    QVERIFY(damaged.open(QIODevice::WriteOnly));
    damaged.write("not a video");
    damaged.close();
    Screen screen;
    QVERIFY(screen.open(m_log));
    screen.video.open(file("damaged.mp4"));
    screen.video.open(file("minute.ts"));
    QTRY_COMPARE(screen.video.spans().size(), 1);
    QVERIFY(screen.video.errorText().isEmpty());
    screen.video.setCurrentIndex(0);
    QVERIFY(!screen.video.isReading());
    QVERIFY(!screen.video.errorText().isEmpty());
    QVERIFY(!screen.player.isLoaded());
    screen.video.close();
    QCOMPARE(screen.video.name(), "minute.ts");
    QTRY_VERIFY(screen.player.isLoaded());
}

void TestFlightVideo::opensAVideoWithoutTelemetry()
{
    Screen screen;
    QVERIFY(screen.open(file("silent.mp4")));
    QTRY_VERIFY(screen.player.isLoaded());
    QVERIFY(screen.flight.isOnlyVideo());
    QCOMPARE(screen.flight.title(), "silent.mp4");
    QVERIFY(!screen.flight.flightId().isEmpty());
    const double lengthS = double(screen.player.index()->durationUs) / 1e6;
    QCOMPARE(screen.flight.durationS(), lengthS);
    QCOMPARE(screen.video.startS(), 0.0);
    QVERIFY(screen.video.isAtCursor());
    screen.flight.seek(lengthS / 2);
    QVERIFY(screen.video.isAtCursor());

    QVERIFY(!screen.flight.coordinate().isValid());
    QVERIFY(screen.flight.track().isEmpty());
    QVERIFY(screen.flight.events().isEmpty());
    QVERIFY(!screen.flight.isLinkLost());
    QVERIFY(std::isnan(screen.flight.altitudeM()));

    QVERIFY(screen.open(m_log));
    QVERIFY(!screen.flight.isOnlyVideo());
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

void TestFlightVideo::subtitlesNextToTheVideo()
{
    QVERIFY(QFile::copy(path("silent.mp4"), path("drone.mp4")));
    QFile file(path("drone.SRT"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    for (int tenth = 0; tenth < kVideoS * 10; ++tenth) {
        // 1 m to the north in a tenth of a second.
        file.write(QString("%1\n00:00:0%2,%3 --> 00:00:0%2,%4\n2026-05-12 13:30:0%2.%3\n"
                           "[latitude: %5] [longitude: 20.5] [rel_alt: 40.0 abs_alt: 157.0]\n\n")
                       .arg(tenth + 1)
                       .arg(tenth / 10)
                       .arg(tenth % 10 * 100, 3, 10, QChar('0'))
                       .arg(tenth % 10 * 100 + 99, 3, 10, QChar('0'))
                       .arg(44.8 + tenth / 111'195.0, 0, 'f', 7)
                       .toUtf8());
    }
    file.close();

    Screen screen;
    QVERIFY(screen.open(this->file("drone.mp4")));
    QCOMPARE(screen.flight.startTime(), QDateTime(QDate(2026, 5, 12), QTime(13, 30)));
    QTRY_VERIFY(screen.player.isLoaded());
    QCOMPARE(screen.video.alignment(), FlightVideo::FromTelemetry);
    QVERIFY(isNear(screen.video.startS(), 0, 0.001));
    screen.flight.seek(4);
    QTRY_COMPARE(screen.shownNumber(), 100);
    QVERIFY(isNear(screen.flight.altitudeM(), 40));
    QVERIFY(isNear(screen.flight.speedMps(), 10, 0.2));
    QVERIFY(isNear(screen.flight.headingDeg(), 0, 0.5) || isNear(screen.flight.headingDeg(), 360, 0.5));
    QVERIFY(screen.flight.vehicle()->headingIsCourse);
}

namespace {

std::vector<groundseen::ReceivedMessage> heartbeatAt(std::int64_t timeUs)
{
    groundseen::ReceivedMessage received{.timestampUs = timeUs};
    mavlink_msg_heartbeat_pack(1, MAV_COMP_ID_AUTOPILOT1, &received.message, MAV_TYPE_QUADROTOR,
                               MAV_AUTOPILOT_ARDUPILOTMEGA, 0, 0, MAV_STATE_ACTIVE);
    return {received};
}

std::int64_t nowUs()
{
    return QDateTime::currentMSecsSinceEpoch() * 1000;
}

// A drone and its camera, both on this computer.
struct LiveScreen : Screen {
    CameraStandIn stream;
    LiveVideo camera;
    QTimer drone;

    LiveScreen(const QString &video, const QString &folder) : stream(video, kVideoS)
    {
        camera.setProperty("address", stream.address());
        camera.setProperty("folder", folder);
        this->video.setCamera(&camera);
        QObject::connect(&drone, &QTimer::timeout, [this] { flight.addLive(heartbeatAt(nowUs()), nowUs()); });
        flight.startLive();
    }
};

} // namespace

void TestFlightVideo::liveVideoCountsAsWatchedAtOnce()
{
    LiveScreen screen(this->path("minute.ts"), this->path("recordings"));
    WatchedVideo watched;
    watched.setVideo(&screen.video);
    screen.drone.start(100);
    screen.camera.start();
    QTRY_VERIFY(screen.video.isLive() && screen.video.isRecording() && screen.video.endS() - screen.video.startS() > 1);
    QVERIFY(screen.video.spans().last().growing);
    // It is written down every three seconds, but nobody must see that.
    const auto leftS = [&] { return (1 - watched.part()) * (screen.video.endS() - screen.video.startS()); };
    const double beforeTheFirstPictureS = leftS();
    double mostS = 0;
    for (int i = 0; i < 90; ++i) {
        QTest::qWait(50);
        mostS = std::max(mostS, leftS());
        QVERIFY(!std::isnan(watched.newestStartS()));
    }
    QVERIFY2(mostS < beforeTheFirstPictureS + 0.05, qPrintable(QString::number(mostS)));

    // Looking back leaves the newest part unwatched.
    screen.flight.seek(0);
    QTRY_VERIFY(watched.part() < 1);
    QVERIFY(std::isnan(watched.newestStartS()));
    screen.drone.stop();
    screen.flight.finishLive();
    screen.camera.stop();
    QTRY_VERIFY(!screen.video.isRecording());
    QVERIFY(!screen.video.spans().last().growing);
}

void TestFlightVideo::cameraIsPartOfALiveFlight()
{
    const QString id = QStringLiteral("live_with_a_camera");
    QString path;
    double startS = 0;
    {
        LiveScreen screen(this->path("minute.ts"), this->path("recordings"));
        screen.drone.start(100);
        QTRY_VERIFY(screen.flight.isLoaded());
        screen.flight.setLiveId(id);
        QTest::qWait(700);
        screen.camera.start();
        QTRY_VERIFY(screen.video.isLive() && screen.shownNumber() > 40);
        QVERIFY(screen.video.isRecording());
        QCOMPARE(screen.video.alignment(), FlightVideo::FromArrival);
        startS = screen.video.startS();
        QVERIFY(startS > 0.6 && startS < 2.5);
        // The newest picture and the newest telemetry were made at the same time.
        QVERIFY(isNear(startS + screen.player.pictureTimeS(), screen.flight.positionS(), 0.4));

        // Back to what the camera saw a moment ago, while it goes on.
        screen.flight.seek(startS + 1.02);
        QVERIFY(!screen.video.isLive());
        QVERIFY(screen.video.isAtCursor());
        QTRY_COMPARE(screen.shownNumber(), 25);
        QTest::qWait(300);
        QCOMPARE(screen.shownNumber(), 25);
        QVERIFY(screen.video.spans().first().endS > 2);

        screen.flight.seek(screen.flight.durationS() + 1);
        QVERIFY(screen.video.isLive());
        QTRY_VERIFY(screen.shownNumber() > 60);

        path = screen.video.currentPath();
        screen.drone.stop();
        screen.flight.finishLive();
        screen.camera.stop();
        QVERIFY(!screen.video.isLive());
        QTRY_VERIFY(!screen.video.isRecording());
        startS = screen.video.startS();
        screen.flight.seek(startS + 2.02);
        QTRY_COMPARE(screen.shownNumber(), 50);
    }
    const QList<FlightNotes::Video> saved = FlightNotes::savedCamera(id).videos;
    QCOMPARE(saved.size(), 1);
    QCOMPARE(saved.first().path, path);
    QVERIFY(std::abs(saved.first().recordedUs - nowUs()) < 60'000'000);
    QVERIFY(isNear(saved.first().startS, startS, 1e-6));
    QVERIFY(saved.first().endS > saved.first().startS + 2);
}

void TestFlightVideo::cameraMayBeThereBeforeTheDrone()
{
    LiveScreen screen(path("minute.ts"), path("early"));
    screen.camera.start();
    QTRY_VERIFY(screen.shownNumber() > 25);
    QVERIFY(screen.video.isLive());
    QVERIFY(screen.flight.isOnlyVideo());
    QTRY_VERIFY(isNear(screen.flight.positionS(), screen.player.pictureTimeS(), 0.1));
    screen.drone.start(100);
    QTRY_VERIFY(!screen.flight.isOnlyVideo());
    screen.flight.setLiveId(QStringLiteral("live_with_an_early_camera"));
    QCOMPARE(screen.video.names().size(), 1);
    // The stand-in sends equal parts of the file, not of the time, so this is not exactly a second.
    QVERIFY(screen.video.startS() < -0.3);
    QTRY_VERIFY(!screen.video.spans().isEmpty());
    const int numberBefore = screen.shownNumber();
    QTRY_VERIFY(screen.shownNumber() > numberBefore + 10);
    QVERIFY(screen.video.isLive());

    // The camera of the last flight has nothing to do with another one.
    screen.camera.stop();
    screen.flight.finishLive();
    screen.drone.stop();
    screen.flight.startLive();
    QVERIFY(screen.video.name().isEmpty());
    QTest::qWait(200);
    QVERIFY(screen.video.name().isEmpty());
}

QTEST_GUILESS_MAIN(TestFlightVideo)
#include "tst_flight_video.moc"
