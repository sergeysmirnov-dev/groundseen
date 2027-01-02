// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "camera_stand_in.h"
#include "models/hint_search.h"
#include "models/json_file.h"
#include "video_fixture.h"

#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <algorithm>
#include <memory>

namespace {

constexpr std::int64_t kStartUs = 1'778'581'800'000'000; // 12 May 2026, 10:30 UTC
constexpr int kVideoS = 8;
// The test model finds red squares of this size, see tools/make_test_model.py.
constexpr int kSquarePx = 48;

// Finds red squares instead of people.
const QString kRedFinder = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/red_finder.onnx");

// The drone flies 10 m/s and looks down. Sometimes there is a red square in the picture, in one of its
// rows, and it does not move.
struct RedSquare {
    double fromS = 0;
    double untilS = 0;
    int row = 0;
    int sidePx = kSquarePx;
    int column = 2;
};

// Without telemetry the ground has spots, and the camera may pass one column of them in a second.
bool writeVideo(const QString &path, const QList<RedSquare> &squares, bool withTelemetry = true, bool moves = false)
{
    const VideoWriter::Settings settings{.withKlv = withTelemetry};
    VideoWriter writer(path, settings);
    for (int number = 0; number < kVideoS * settings.framesPerSecond; ++number) {
        const double timeS = double(number) / settings.framesPerSecond;
        if (withTelemetry && number % 5 == 0 && !writer.addKlv(klvPacketOf(telemetryAt(kStartUs, timeS))))
            return false;
        QImage picture(settings.size, QImage::Format_RGB32);
        picture.fill(QColor(90, 120, 70));
        const int flownPx = moves ? int(std::lround(timeS * kSquarePx)) : 0;
        for (int spot = 0; !withTelemetry && spot < 200; ++spot) {
            const QColor color(60 + spot * 37 % 90, 90 + spot * 53 % 90, 50 + spot * 29 % 60);
            QPainter(&picture).fillRect(spot * 311 % 2300 - flownPx, spot * 173 % 700, 90, 60, color);
        }
        for (const RedSquare &square : squares) {
            if (timeS >= square.fromS && timeS < square.untilS)
                QPainter(&picture).fillRect(square.column * kSquarePx - flownPx, square.row * kSquarePx, square.sidePx, square.sidePx, Qt::red);
        }
        if (!writer.addPicture(picture))
            return false;
    }
    return writer.isOpen();
}

// A flight that was read from its video, with everything the search needs.
struct Screen {
    FlightReplay flight;
    FlightNotes notes;
    CoverageCheck coverage;
    VideoPlayer player;
    FlightVideo video;
    HintSearch search;

    Screen()
    {
        notes.setFlight(&flight);
        coverage.setNotes(&notes);
        video.setPlayer(&player);
        video.setNotes(&notes);
        search.setVideo(&video);
        search.setCoverage(&coverage);
        search.setModelPath(kRedFinder);
    }

    bool open(const QString &path)
    {
        flight.open(QUrl::fromLocalFile(path));
        const bool ready = QTest::qWaitFor([this] { return !flight.isLoading() && player.isLoaded(); });
        coverage.setVideoSize(video.pictureSize());
        return ready && QTest::qWaitFor([this] { return !coverage.isBusy(); });
    }
    bool searchAll()
    {
        search.start();
        return QTest::qWaitFor([this] { return !search.isRunning(); }, 20'000);
    }
};

} // namespace

class TestHintSearch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();
    void findsPlacesInTheVideo();
    void joinsPicturesOfOnePlace();
    void makesMarkersOfTheVerdicts();
    void crowdIsOneGroup();
    void crowdHidesNobody();
    void remembersEverything();
    void goesOnAfterAStop();
    void framesTheFindingInThePicture();
    void framesStayBetweenThePictures();
    void looksAgainThoroughly();
    void hidesUnsureHints();
    void worksWithoutTheCameraDirection();
    void worksWithoutTelemetry();
    void frameStaysOnTheGroundWithoutTelemetry();
    void frameDoesNotSlideToAnotherThing();
    void searchesWhileTheCameraFilms_data();
    void searchesWhileTheCameraFilms();
    void framesStayOnALivePicture();
    void framesFollowThePictureAndNotTheDrone();
    void searchesACameraWithoutADrone();
    void explainsABadModel();
    void forgetsAnotherFlight();

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    QString m_path; // red at 2 and at 6 seconds
};

void TestHintSearch::initTestCase()
{
    if (!HintSearch::isAvailable())
        QSKIP("Built without ONNX Runtime.");
    QStandardPaths::setTestModeEnabled(true);
    m_folder = std::make_unique<QTemporaryDir>();
    m_path = m_folder->filePath("flight.ts");
    QVERIFY(writeVideo(m_path, {{2, 3, 1}, {6, 7, 1}}));
}

void TestHintSearch::init()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestHintSearch::cleanupTestCase()
{
    init();
}

void TestHintSearch::findsPlacesInTheVideo()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    QCOMPARE(screen.search.progress(), 0.0);
    QVERIFY(screen.search.isModelFound());
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.errorText(), QString());
    QCOMPARE(screen.search.progress(), 1.0);

    // The same part of the picture, but the drone has flown 40 m.
    const QList<HintItem> hints = screen.search.hints();
    QCOMPARE(hints.size(), 2);
    QCOMPARE(screen.search.uncheckedCount(), 2);
    QVERIFY(std::abs(hints[0].timeS - 2) < 0.1);
    QVERIFY(std::abs(hints[1].timeS - 6) < 0.1);
    for (const HintItem &hint : hints) {
        QVERIFY(hint.percent > 80);
        QVERIFY(hint.coordinate.isValid());
        const QByteArray jpeg = QByteArray::fromBase64(hint.picture.section(',', 1).toLatin1());
        const QColor middle = QImage::fromData(jpeg, "jpg").pixelColor(48, 48);
        QVERIFY(middle.red() > 180 && middle.green() < 80);
    }
    QVERIFY(std::abs(hints[0].coordinate.distanceTo(hints[1].coordinate) - 40) < 3);
}

void TestHintSearch::joinsPicturesOfOnePlace()
{
    const QString path = m_folder->filePath("near.ts");
    // In a second the ground moves down by 55 pixels, about one row.
    QVERIFY(writeVideo(path, {{3, 4, 1}, {4, 5, 2}}));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 1);
    QCOMPARE(screen.search.hints().first().pictureCount, 2);
}

void TestHintSearch::makesMarkersOfTheVerdicts()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    QVERIFY(screen.searchAll());
    const HintItem first = screen.search.hints().first();
    screen.search.judge(0, HintSearch::Clue);
    QCOMPARE(screen.search.hints().size(), 1);
    QCOMPARE(screen.search.checkedCount(), 1);
    QCOMPARE(screen.notes.markers().size(), 1);
    QCOMPARE(screen.notes.markers().first().name, QString("A clue"));
    QCOMPARE(screen.notes.markers().first().kind, int(FlightNotes::Clue));
    QCOMPARE(screen.notes.markers().first().coordinate, first.coordinate);
    QCOMPARE(screen.notes.markers().first().timeS, first.timeS);

    screen.search.judge(1, HintSearch::Mistake);
    QCOMPARE(screen.search.hints().size(), 0);
    QCOMPARE(screen.notes.markers().size(), 1);

    // The operator changes the verdict and then takes it back.
    screen.search.setShowChecked(true);
    QCOMPARE(screen.search.hints().size(), 2);
    QCOMPARE(screen.search.hints()[0].verdict, int(HintSearch::Clue));
    screen.search.judge(0, HintSearch::Person);
    QCOMPARE(screen.notes.markers().size(), 1);
    QCOMPARE(screen.notes.markers().first().name, QString("Possibly a person"));
    screen.search.judge(0, HintSearch::Unchecked);
    QCOMPARE(screen.notes.markers().size(), 0);
    QCOMPARE(screen.search.uncheckedCount(), 1);
    screen.search.judge(7, HintSearch::Person); // no such hint
    QCOMPARE(screen.notes.markers().size(), 0);
}

// Five people close together and one alone, 40 m away.
void TestHintSearch::crowdIsOneGroup()
{
    const QString path = m_folder->filePath("crowd.ts");
    QVERIFY(writeVideo(path, {{2, 3, 1, kSquarePx, 0}, {2, 3, 1, kSquarePx, 1}, {2, 3, 1, kSquarePx, 2},
                              {2, 3, 2, kSquarePx, 0}, {2, 3, 2, kSquarePx, 1}, {2, 3, 1, kSquarePx, 5}}));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.searchAll());
    HintSearch &search = screen.search;
    const auto groups = [&search] { return search.groups()->items(); };
    QCOMPARE(search.hints().size(), 6);
    QCOMPARE(groups().size(), 2);
    QCOMPARE(groups()[0].count, 5);
    QCOMPARE(groups()[1].count, 1);
    const int crowd = groups()[0].number;

    // The group stays while its hints are checked one by one, and the next one is chosen.
    search.openGroup(crowd);
    QCOMPARE(search.openedHints()->items().size(), 5);
    QCOMPARE(search.chosenHint().number, groups()[0].best.number);
    const QList<HintItem> all = search.openedHints()->items();
    search.chooseHint(all[1].number);
    search.judge(all[1].number, HintSearch::Mistake);
    QCOMPARE(search.chosenHint().number, all[2].number);
    search.chooseHint(all[4].number);
    search.judge(all[4].number, HintSearch::Mistake);
    QCOMPARE(search.chosenHint().number, all[3].number);
    QCOMPARE(groups().size(), 2);
    QCOMPARE(groups()[0].count, 3);
    QCOMPARE(groups()[0].number, crowd);
    QCOMPARE(search.openedGroup(), crowd);

    // Another limit joins everything again, but the same hint stays open.
    const QGeoCoordinate chosen = search.chosenHint().coordinate;
    search.setLeastPercent(search.leastPercent() + 1);
    QCOMPARE(search.openedHints()->items().size(), 3);
    QCOMPARE(search.chosenHint().coordinate, chosen);

    search.judgeGroup(search.openedGroup(), HintSearch::Person);
    QCOMPARE(search.openedGroup(), -1);
    QCOMPARE(groups().size(), 1);
    QCOMPARE(search.uncheckedCount(), 1);
    QCOMPARE(screen.notes.markers().size(), 1);
    QCOMPARE(screen.notes.markers().first().name, QString("Possibly people: 3"));

    // One of the three was wrong: the marker goes on standing for the others.
    search.setShowChecked(true);
    QCOMPARE(groups()[0].count, 5);
    QCOMPARE(groups()[0].uncheckedCount, 0);
    const QList<HintItem> hints = search.hints();
    const auto marked = std::ranges::find(hints, screen.notes.markers().first().coordinate, &HintItem::coordinate);
    QVERIFY(marked != hints.end());
    search.judge(marked->number, HintSearch::Mistake);
    QCOMPARE(screen.notes.markers().size(), 1);
    QCOMPARE(screen.notes.markers().first().name, QString("Possibly people: 2"));

    search.judgeGroup(groups()[0].number, HintSearch::Unchecked);
    QCOMPARE(screen.notes.markers().size(), 0);
    QCOMPARE(search.uncheckedCount(), 6);
    search.judgeGroup(7, HintSearch::Person); // no such group
    QCOMPARE(search.uncheckedCount(), 6);
}

// More hints than the list has places, and the least sure one is alone.
void TestHintSearch::crowdHidesNobody()
{
    {
        Screen screen;
        QVERIFY(screen.open(m_path));
        QVERIFY(screen.searchAll());
    }
    Screen screen;
    QVERIFY(screen.open(m_path));
    const QString path = FlightNotes::filePath(screen.flight.flightId()).chopped(5) + ".hints.json";
    QJsonObject saved = readJsonFile(path).value();
    QJsonArray videos = saved["videos"].toArray();
    QJsonObject video = videos[0].toObject();
    const auto thing = [](double left, double top, double confidence) {
        return QJsonObject{{"box", QJsonArray{left, top, left + 0.01, top + 0.02}}, {"confidence", confidence}};
    };
    QJsonArray things{thing(0.9, 0.1, 0.4)};
    for (int i = 0; i < 2 * HintSearch::maxGroups; ++i)
        things.append(thing(0.1 + i % 20 * 0.008, 0.5 + i / 20 * 0.016, 0.9));
    video["pictures"] = QJsonArray{QJsonObject{{"timeUs", 2'000'000}, {"found", things}}};
    videos[0] = video;
    saved["videos"] = videos;
    QCOMPARE(writeJsonFile(path, saved), QString());

    Screen again;
    QVERIFY(again.open(m_path));
    QTRY_COMPARE(again.search.uncheckedCount(), 2 * HintSearch::maxGroups + 1);
    QCOMPARE(again.search.hints().size(), 2 * HintSearch::maxGroups + 1);
    QVERIFY(std::ranges::any_of(again.search.groups()->items(), [](const HintGroupItem &group) { return group.count == 1; }));
}

void TestHintSearch::remembersEverything()
{
    QString picture;
    {
        Screen screen;
        QVERIFY(screen.open(m_path));
        QVERIFY(screen.searchAll());
        screen.search.judge(0, HintSearch::Mistake);
        picture = screen.search.hints().first().picture;
    }
    Screen screen;
    QVERIFY(screen.open(m_path));
    QTRY_COMPARE(screen.search.hints().size(), 1);
    QCOMPARE(screen.search.hints().first().picture, picture);
    QCOMPARE(screen.search.checkedCount(), 1);
    QCOMPARE(screen.search.progress(), 1.0);
    // Nothing is left to search.
    screen.search.start();
    QVERIFY(!screen.search.isRunning());
}

void TestHintSearch::goesOnAfterAStop()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    screen.search.start();
    QVERIFY(screen.search.isRunning());
    QTRY_VERIFY(screen.search.progress() > 0);
    screen.search.stop();
    QVERIFY(!screen.search.isRunning());
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.progress(), 1.0);
    QCOMPARE(screen.search.hints().size(), 2);
}

void TestHintSearch::framesTheFindingInThePicture()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.marks().size(), 0);
    screen.flight.seek(2);
    QCOMPARE(screen.search.marks().size(), 1);
    const QRectF box = screen.search.marks().first().box;
    QVERIFY(std::abs(box.left() * 320 - 2 * kSquarePx) < 2);
    QVERIFY(std::abs(box.top() * 180 - kSquarePx) < 2);
    // The drone flies on, so the place moves down in the picture.
    screen.flight.seek(2.3);
    QCOMPARE(screen.search.marks().size(), 1);
    QVERIFY(screen.search.marks().first().box.top() > box.top() + 0.02);
    screen.flight.seek(4);
    QCOMPARE(screen.search.marks().size(), 0);

    screen.search.judge(0, HintSearch::Mistake);
    screen.search.judge(1, HintSearch::Mistake);
    screen.flight.seek(2);
    QCOMPARE(screen.search.marks().size(), 0);
}

void TestHintSearch::framesStayBetweenThePictures()
{
    const QString path = m_folder->filePath("near.ts");
    QVERIFY(QFile::exists(path) || writeVideo(path, {{3, 4, 1}, {4, 5, 2}}));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.searchAll());
    // One frame, although two pictures around show the place.
    for (const double timeS : {2.5, 3.0, 3.4, 3.6, 4.0, 4.6}) {
        screen.flight.seek(timeS);
        QCOMPARE(screen.search.marks().size(), 1);
    }
    screen.search.judge(0, HintSearch::Mistake);
    QCOMPARE(screen.search.marks().size(), 0);
}

void TestHintSearch::looksAgainThoroughly()
{
    // The second one is too small for the usual search.
    const QString path = m_folder->filePath("small.ts");
    QVERIFY(writeVideo(path, {{2, 3, 1}, {5, 6, 1, kSquarePx / 2}}));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 1);
    screen.search.judge(0, HintSearch::Person);

    screen.search.setThorough(true);
    QCOMPARE(screen.search.progress(), 0.0);
    QCOMPARE(screen.search.checkedCount(), 1);
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.progress(), 1.0);
    QCOMPARE(screen.search.checkedCount(), 1);
    QCOMPARE(screen.search.uncheckedCount(), 1);
    QVERIFY(std::abs(screen.search.hints().first().timeS - 5) < 0.1);
    screen.search.setThorough(false);
    QCOMPARE(screen.search.progress(), 1.0);
}

void TestHintSearch::hidesUnsureHints()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    QVERIFY(screen.searchAll());
    screen.search.setLeastPercent(1000);
    QCOMPARE(screen.search.leastPercent(), 95);
    const int count = int(std::ranges::count_if(screen.search.hints(), [](const HintItem &h) { return h.percent < 95; }));
    QCOMPARE(count, 0);
    screen.search.setLeastPercent(0);
    QCOMPARE(screen.search.leastPercent(), HintSearch::lowestPercent());
    QCOMPARE(screen.search.hints().size(), 2);
}

void TestHintSearch::worksWithoutTheCameraDirection()
{
    const QString path = m_folder->filePath("numbered.ts");
    QVERIFY(writeVideo(path, {{2, 3, 1}}));
    Screen screen;
    // The survey flight has no video of its own, and nobody said where its camera looked.
    screen.flight.open(QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")));
    QTRY_VERIFY(screen.flight.isLoaded());
    screen.video.open(QUrl::fromLocalFile(path));
    QTRY_VERIFY(screen.player.isLoaded());
    screen.video.setStartS(300);
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 1);
    screen.search.judge(0, HintSearch::Person);
    QCOMPARE(screen.notes.markers().size(), 1);
    QVERIFY(screen.notes.markers().first().coordinate.isValid());
}

void TestHintSearch::worksWithoutTelemetry()
{
    const QString path = m_folder->filePath("silent.mp4");
    QVERIFY(writeVideo(path, {{2, 6, 1}, {4, 5, 3}}, false));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.flight.isOnlyVideo());
    QVERIFY(screen.searchAll());
    // One hint for four pictures of the same thing, and another one next to it.
    QCOMPARE(screen.search.hints().size(), 2);
    QCOMPARE(screen.search.hints()[0].pictureCount, 4);
    QCOMPARE(screen.search.hints()[1].pictureCount, 1);
    QVERIFY(!screen.search.hints()[0].coordinate.isValid());

    // One frame for each at any moment, not one for each picture.
    for (const auto &[timeS, count] : {std::pair{2.5, 1}, {3.4, 1}, {4.0, 2}, {1.0, 0}, {7.0, 0}}) {
        screen.flight.seek(timeS);
        QCOMPARE(screen.search.marks().size(), count);
    }

    // There is no place for a marker, but the verdict stays.
    screen.search.judge(0, HintSearch::Person);
    QCOMPARE(screen.search.checkedCount(), 1);
    QCOMPARE(screen.notes.markers().size(), 0);
    QTRY_VERIFY(!screen.search.isSaving());
    Screen again;
    QVERIFY(again.open(path));
    QTRY_COMPARE(again.search.checkedCount(), 1);
    QCOMPARE(again.search.hints().size(), 1);
}

void TestHintSearch::frameStaysOnTheGroundWithoutTelemetry()
{
    const QString path = m_folder->filePath("moving.mp4");
    QVERIFY(writeVideo(path, {{.fromS = 2, .untilS = 4.9, .row = 1, .column = 7}}, false, true));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 1);
    QCOMPARE(screen.search.hints()[0].pictureCount, 3);
    // Between two searched pictures and after the last one.
    for (const double timeS : {2.0, 2.5, 3.2, 4.4}) {
        screen.flight.seek(timeS);
        QCOMPARE(screen.search.marks().size(), 1);
        const double leftPx = screen.search.marks()[0].box.left() * screen.video.pictureSize().width();
        QVERIFY2(std::abs(leftPx - (7 - timeS) * kSquarePx) < 8, qPrintable(QString("%1 s: %2").arg(timeS).arg(leftPx)));
    }
}

void TestHintSearch::frameDoesNotSlideToAnotherThing()
{
    const QString path = m_folder->filePath("two.mp4");
    // The first one is gone before the second one, four sizes away, is seen.
    QVERIFY(writeVideo(path, {{.fromS = 2, .untilS = 3.5, .column = 0}, {.fromS = 3.5, .untilS = 5.5, .column = 4}}, false));
    Screen screen;
    QVERIFY(screen.open(path));
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 2);
    for (const auto &[timeS, column] : {std::pair{3.3, 0}, {3.7, 4}}) {
        screen.flight.seek(timeS);
        QCOMPARE(screen.search.marks().size(), 1);
        QVERIFY(std::abs(screen.search.marks()[0].box.left() * screen.video.pictureSize().width() - column * kSquarePx) < 8);
    }
}

void TestHintSearch::searchesWhileTheCameraFilms_data()
{
    QTest::addColumn<double>("startS");
    QTest::newRow("from the beginning") << 0.0;
    // Too much for one part, so some pictures have to wait.
    QTest::newRow("late") << 6.7;
}

void TestHintSearch::searchesWhileTheCameraFilms()
{
    QFETCH(double, startS);
    const QString id = QStringLiteral("live_search_%1").arg(startS);
    Screen screen;
    CameraStandIn stream(m_path, kVideoS);
    LiveVideo camera;
    camera.setProperty("address", stream.address());
    camera.setProperty("folder", m_folder->filePath(id));
    screen.video.setCamera(&camera);
    QTimer drone;
    connect(&drone, &QTimer::timeout, &screen.flight, [&screen] {
        const std::int64_t nowUs = QDateTime::currentMSecsSinceEpoch() * 1000;
        groundseen::ReceivedMessage received{.timestampUs = nowUs};
        mavlink_msg_heartbeat_pack(1, MAV_COMP_ID_AUTOPILOT1, &received.message, MAV_TYPE_QUADROTOR,
                                   MAV_AUTOPILOT_ARDUPILOTMEGA, 0, 0, MAV_STATE_ACTIVE);
        screen.flight.addLive({received}, nowUs);
    });
    screen.flight.startLive();
    drone.start(100);
    camera.start();
    QTRY_VERIFY(screen.flight.isLoaded() && screen.video.isRecording());
    screen.flight.setLiveId(id);
    QTRY_VERIFY_WITH_TIMEOUT(screen.search.behindS() >= startS, 10'000);
    screen.search.start();
    QVERIFY(screen.search.isRunning());

    // The first square is there before the camera has shown the second one.
    if (startS == 0) {
        QTRY_COMPARE_WITH_TIMEOUT(screen.search.hints().size(), 1, 10'000);
        QVERIFY(screen.video.isRecording());
        QVERIFY(screen.search.behindS() < 3);
        QVERIFY(screen.search.isRunning());
    }
    QTRY_VERIFY_WITH_TIMEOUT(!screen.video.isRecording(), 10'000);
    camera.stop();
    screen.flight.finishLive();
    drone.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!screen.search.isRunning(), 10'000);
    QCOMPARE(screen.search.errorText(), QString());
    QCOMPARE(screen.search.behindS(), -1);
    QCOMPARE(screen.search.progress(), 1);
    QCOMPARE(screen.search.hints().size(), 2);
    QTRY_VERIFY(QFile::exists(FlightNotes::filePath(id).chopped(5) + ".hints.json"));
}

void TestHintSearch::framesStayOnALivePicture()
{
    Screen screen;
    CameraStandIn stream(m_path, kVideoS);
    LiveVideo camera;
    camera.setProperty("address", stream.address());
    camera.setProperty("folder", m_folder->filePath("with_drone"));
    screen.video.setCamera(&camera);
    // 10 m/s to the north. The newest message never has a next one.
    QTimer drone;
    double flownM = 0;
    connect(&drone, &QTimer::timeout, &screen.flight, [&] {
        const std::int64_t nowUs = QDateTime::currentMSecsSinceEpoch() * 1000;
        std::vector<groundseen::ReceivedMessage> messages(3, {.timestampUs = nowUs});
        mavlink_msg_heartbeat_pack(1, MAV_COMP_ID_AUTOPILOT1, &messages[0].message, MAV_TYPE_QUADROTOR,
                                   MAV_AUTOPILOT_ARDUPILOTMEGA, 0, 0, MAV_STATE_ACTIVE);
        mavlink_msg_attitude_pack(1, MAV_COMP_ID_AUTOPILOT1, &messages[1].message, 0, 0, 0, 0, 0, 0, 0);
        messages[2].timestampUs = nowUs - 20'000;
        std::swap(messages[1], messages[2]);
        flownM += 1;
        mavlink_msg_global_position_int_pack(1, MAV_COMP_ID_AUTOPILOT1, &messages[1].message, 0,
                                             -353'633'000 + int(flownM * 89.9), 1'491'652'000, 634'000, 50'000, 1000, 0, 0, 0);
        screen.flight.addLive(messages, nowUs);
    });
    screen.flight.startLive();
    drone.start(100);
    camera.start();
    QTRY_VERIFY(screen.flight.isLoaded() && screen.video.isRecording());
    screen.coverage.setVideoSize(screen.video.pictureSize());
    screen.notes.setCameraDirection(FlightNotes::StraightDown);
    screen.search.start();
    QTRY_COMPARE_WITH_TIMEOUT(screen.search.marks().size(), 1, 10'000);
    QVERIFY(screen.video.isLive());
    QVERIFY(screen.search.hints().first().coordinate.isValid());
    drone.stop();
    camera.stop();
    screen.flight.finishLive();
}

void TestHintSearch::framesFollowThePictureAndNotTheDrone()
{
    const QString path = m_folder->filePath("strange.mp4");
    QVERIFY(writeVideo(path, {{.fromS = 2, .untilS = 4.9, .row = 1, .column = 7}}, false, true));
    Screen screen;
    // The drone of this log flew somewhere else, as if the times were wrong.
    screen.flight.open(QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")));
    QTRY_VERIFY(screen.flight.isLoaded());
    screen.video.open(QUrl::fromLocalFile(path));
    QTRY_VERIFY(screen.player.isLoaded());
    screen.video.setStartS(100);
    screen.coverage.setVideoSize(screen.video.pictureSize());
    QVERIFY(screen.searchAll());
    QVERIFY(screen.search.hints().first().coordinate.isValid());
    for (const double timeS : {2.1, 2.5, 3.2, 3.7}) {
        screen.flight.seek(100 + timeS);
        QCOMPARE(screen.search.marks().size(), 1);
        const double leftPx = screen.search.marks()[0].box.left() * screen.video.pictureSize().width();
        QVERIFY2(std::abs(leftPx - (7 - timeS) * kSquarePx) < 8, qPrintable(QString("%1 s: %2").arg(timeS).arg(leftPx)));
    }
}

void TestHintSearch::searchesACameraWithoutADrone()
{
    QString path;
    {
        Screen screen;
        CameraStandIn stream(m_path, kVideoS);
        LiveVideo camera;
        camera.setProperty("address", stream.address());
        camera.setProperty("folder", m_folder->filePath("no_drone"));
        screen.video.setCamera(&camera);
        screen.flight.startLive();
        camera.start();
        QTRY_VERIFY(screen.video.isRecording());
        path = screen.video.currentPath();
        screen.search.start();
        QTRY_COMPARE_WITH_TIMEOUT(screen.search.hints().size(), 1, 10'000);
        QVERIFY(screen.video.isLive());
        screen.flight.seek(screen.search.hints().first().timeS);
        QCOMPARE(screen.search.marks().size(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(!screen.video.isRecording(), 10'000);
        camera.stop();
        screen.flight.finishLive();
        QTRY_VERIFY_WITH_TIMEOUT(!screen.search.isRunning(), 10'000);
        QCOMPARE(screen.search.hints().size(), 2);
    }
    // They are there again when the recording is opened.
    Screen screen;
    QVERIFY(screen.open(path));
    QCOMPARE(screen.search.progress(), 1);
    QCOMPARE(screen.search.hints().size(), 2);
}

void TestHintSearch::explainsABadModel()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    screen.search.setModelPath(m_folder->filePath("none.onnx"));
    QVERIFY(!screen.search.isModelFound());
    screen.search.start();
    QVERIFY(!screen.search.isRunning());

    screen.search.setModelPath(m_path); // not a model at all
    QVERIFY(screen.searchAll());
    QVERIFY(!screen.search.errorText().isEmpty());
    QCOMPARE(screen.search.progress(), 0.0);
    screen.search.setModelPath(kRedFinder);
    QCOMPARE(screen.search.errorText(), QString());
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 2);
}

void TestHintSearch::forgetsAnotherFlight()
{
    Screen screen;
    QVERIFY(screen.open(m_path));
    QVERIFY(screen.searchAll());
    QCOMPARE(screen.search.hints().size(), 2);
    screen.flight.open(QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")));
    QTRY_VERIFY(!screen.flight.isLoading());
    QTRY_COMPARE(screen.search.hints().size(), 0);
    QCOMPARE(screen.search.progress(), 0.0);
}

QTEST_GUILESS_MAIN(TestHintSearch)
#include "tst_hint_search.moc"
