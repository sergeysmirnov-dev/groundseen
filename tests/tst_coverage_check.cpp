// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "elevation_file.h"
#include "live_flight.h"
#include "log_copy.h"
#include "models/coverage_check.h"

#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

namespace {

const QString kSurveyFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");

// Places are given in metres from the takeoff point, like in tools/flight_sim.py.
QGeoCoordinate place(double eastM, double northM)
{
    const double metersPerDegree = 111'320;
    return QGeoCoordinate(-35.3633 + northM / metersPerDegree,
                          149.1652 + eastM / (metersPerDegree * std::cos(qDegreesToRadians(-35.3633))));
}

const QList<QGeoCoordinate> kSite{place(-200, -90), place(200, -90), place(200, 80), place(-200, 80)};

struct Check {
    FlightReplay flight;
    FlightNotes notes;
    CoverageCheck coverage;

    Check()
    {
        notes.setFlight(&flight);
        coverage.setNotes(&notes);
    }

    bool open(const QString &path)
    {
        flight.open(QUrl::fromLocalFile(path));
        return QTest::qWaitFor([this] { return !flight.isLoading(); }) && wait();
    }

    bool wait()
    {
        return QTest::qWaitFor([this] { return !coverage.isBusy(); }, 20'000);
    }
};

double areaOf(const CoverageCheck &coverage)
{
    return coverage.detailedM2() + coverage.coarseM2() + coverage.missedM2();
}

// The survey flight without everything the camera reported.
bool writeLogWithoutCamera(const QString &path)
{
    return copyLog(kSurveyFlight, path, [](std::vector<groundseen::ReceivedMessage> &messages) {
        std::erase_if(messages, [](const groundseen::ReceivedMessage &received) {
            return received.message.msgid == MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS
                || received.message.msgid == MAVLINK_MSG_ID_CAMERA_FOV_STATUS;
        });
    });
}

} // namespace

// The gap, the raised camera and the lost link are planted by tools/flight_sim.py.
class TestCoverageCheck : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void nothingWithoutAFlight();
    void filmedAreaIsShownWithoutASite();
    void plantedGapIsFound();
    void requiredDetailChangesTheResult();
    void unknownCameraDirectionHasToBeConfirmed();
    void enteredViewAngleReplacesTheLog();
    void frameFollowsTheTimeCursor();
    void placeKnowsItsMoments();
    void onlyPhotosCountWhenThereAreAny();
    void lastChangeWins();
    void liveFlightFillsTheMap();
    void elevationFilesChangeTheFrame();
    void missingElevationFileIsNamed();
};

void TestCoverageCheck::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestCoverageCheck-") + QDir(QCoreApplication::applicationDirPath()).dirName());
}

void TestCoverageCheck::cleanupTestCase()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestCoverageCheck::init()
{
    QDir folder(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/flights");
    for (const QString &name : folder.entryList(QDir::Files))
        QVERIFY(folder.remove(name));
}

void TestCoverageCheck::nothingWithoutAFlight()
{
    Check check;
    QVERIFY(check.wait());
    check.coverage.selectPlace(place(0, 0));
    QVERIFY(!check.coverage.isAvailable());
    QVERIFY(check.coverage.frame().isEmpty());
    QVERIFY(check.coverage.place().moments.isEmpty());
}

void TestCoverageCheck::filmedAreaIsShownWithoutASite()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    QCOMPARE(check.coverage.cameraDirection(), FlightNotes::FromLog);
    QVERIFY(check.coverage.isAvailable());
    QVERIFY(!check.coverage.coverage().image.isNull());
    QVERIFY(check.coverage.detailedM2() > 70'000);
    QVERIFY(check.coverage.gaps().isEmpty());
    // GPS is lost for 6 seconds. The link is lost for 10, and the packets next to it are
    // a quarter of a second away.
    QVERIFY(std::abs(check.coverage.withoutPositionS() - 16) < 1);
    QCOMPARE(check.coverage.withoutAngleS(), 0.0);
}

void TestCoverageCheck::plantedGapIsFound()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    QVERIFY(check.wait());

    QVERIFY(std::abs(areaOf(check.coverage) - 400 * 170) < 300);
    QVERIFY(check.coverage.missedM2() > 0);
    // The raised camera leaves 73 x 33 m, the lost link a strip of 4 x 33 m.
    const QList<GapItem> gaps = check.coverage.gaps();
    QCOMPARE(gaps.size(), 2);
    QVERIFY(std::abs(gaps[0].areaM2 - 73.4 * 33.4) < 150);
    QVERIFY(gaps[0].coordinate.distanceTo(place(130, 60)) < 3);
    QVERIFY(std::abs(gaps[1].areaM2 - 4 * 33.4) < 60);
    QVERIFY(gaps[1].coordinate.distanceTo(place(-159, 20)) < 3);
}

void TestCoverageCheck::requiredDetailChangesTheResult()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    QVERIFY(check.wait());
    const double filmedM2 = check.coverage.detailedM2() + check.coverage.coarseM2();
    QVERIFY(check.coverage.detailedM2() > 60'000);

    check.coverage.setRequiredCmPerPixel(1); // from 50 m the camera gives 1.2 cm
    // Only the ground around the takeoff point was filmed from lower.
    QVERIFY(check.coverage.detailedM2() < 1'500);
    QCOMPARE(check.coverage.detailedM2() + check.coverage.coarseM2(), filmedM2);
}

void TestCoverageCheck::unknownCameraDirectionHasToBeConfirmed()
{
    QTemporaryDir folder;
    const QString path = folder.filePath("no_camera.tlog");
    QVERIFY(writeLogWithoutCamera(path));
    Check check;
    QVERIFY(check.open(path));
    QVERIFY(!check.coverage.anglesInLog());
    QVERIFY(!check.coverage.fovInLog());
    QCOMPARE(check.coverage.cameraDirection(), FlightNotes::NotConfirmed);
    QVERIFY(!check.coverage.isAvailable());
    QVERIFY(check.coverage.frame().isEmpty());

    check.notes.setCameraDirection(FlightNotes::StraightDown);
    QVERIFY(check.wait());
    QVERIFY(check.coverage.isAvailable());
    // The other flight has angles in the log and needs no confirmation.
    QVERIFY(check.open(kSurveyFlight));
    QCOMPARE(check.coverage.cameraDirection(), FlightNotes::FromLog);
}

void TestCoverageCheck::enteredViewAngleReplacesTheLog()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    check.coverage.setHorizontalFovDeg(30);
    QVERIFY(check.wait());
    const double withLogM2 = check.coverage.missedM2();

    check.coverage.setFovFromLog(false);
    QVERIFY(check.wait());
    QVERIFY(check.coverage.missedM2() > 2 * withLogM2);
}

void TestCoverageCheck::frameFollowsTheTimeCursor()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    QVERIFY(check.coverage.frame().isEmpty()); // still on the ground

    check.flight.seek(300);
    const QList<QGeoCoordinate> frame = check.coverage.frame();
    QCOMPARE(frame.size(), 4);
    // 46.6 m wide from 50 m.
    QVERIFY(std::abs(frame[0].distanceTo(frame[1]) - 46.6) < 0.3);

    check.flight.seek(255); // no satellites
    QVERIFY(check.coverage.frame().isEmpty());
}

void TestCoverageCheck::placeKnowsItsMoments()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    // Under the line from west to east at 100 m south, passed at 193 s.
    check.coverage.selectPlace(place(0, -100));
    const PlaceItem result = check.coverage.place();
    QCOMPARE(result.moments.size(), 1);
    QVERIFY(std::abs(result.moments[0].bestS - 193) < 0.5);
    QVERIFY(std::abs(result.moments[0].cmPerPixel - 1.21) < 0.02);
    QVERIFY(result.moments[0].detailed);
    QCOMPARE(result.directionCount, 1);

    check.coverage.selectPlace(place(130, 60)); // the middle of the gap
    QVERIFY(check.coverage.place().moments.isEmpty());

    check.coverage.clearPlace();
    QVERIFY(!check.coverage.place().coordinate.isValid());
}

void TestCoverageCheck::onlyPhotosCountWhenThereAreAny()
{
    QTemporaryDir folder;
    const QString path = folder.filePath("photos.tlog");
    // A photo covers 26 m along the line and the drone flies 48 m to the next one.
    QVERIFY(copyLog(kSurveyFlight, path, [](auto &messages) { addPhotos(messages, 16); }));
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    QCOMPARE(check.coverage.photoCount(), 0);
    QCOMPARE(check.coverage.filming(), FlightNotes::WholeFlight);
    check.notes.setSite(kSite);
    QVERIFY(check.wait());
    const double videoM2 = check.coverage.detailedM2();

    QVERIFY(check.open(path));
    check.notes.setSite(kSite); // another recording has its own notes
    QVERIFY(check.wait());
    QVERIFY(std::abs(check.coverage.photoCount() - 1122 / 16) <= 1);
    QCOMPARE(check.coverage.filming(), FlightNotes::OnlyPhotos);
    QVERIFY(check.coverage.detailedM2() < 0.8 * videoM2);
    // Taken right after the lost link, before the first camera angle.
    QCOMPARE(check.coverage.photosWithoutAngle(), 1);
    QVERIFY(check.coverage.cameraText().contains("photos count: 70"));
    check.coverage.selectPlace(place(0, -100));
    QCOMPARE(check.coverage.place().moments.size(), 1);
    QVERIFY(std::abs(check.coverage.place().moments[0].bestS - 192) < 0.01);
    check.coverage.selectPlace(place(21, -100)); // half the way to the next photo
    QVERIFY(check.coverage.place().moments.isEmpty());

    // The user knows that it was a video.
    check.notes.setFilming(FlightNotes::WholeFlight);
    QVERIFY(check.wait());
    QCOMPARE(check.coverage.detailedM2(), videoM2);
}

void TestCoverageCheck::lastChangeWins()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    const QList<QGeoCoordinate> small{place(0, -10), place(10, -10), place(10, 0), place(0, 0)};
    check.notes.setSite(kSite);
    QCoreApplication::processEvents(); // the worker has started
    check.notes.setSite(small);
    QVERIFY(check.wait());
    QVERIFY(std::abs(areaOf(check.coverage) - 100) < 5);
}

void TestCoverageCheck::liveFlightFillsTheMap()
{
    Check recorded;
    QVERIFY(recorded.open(kSurveyFlight));
    recorded.notes.setSite(kSite);
    QVERIFY(recorded.wait());

    Check live;
    LiveFlight flight(kSurveyFlight);
    live.flight.startLive();
    flight.sendUntil(live.flight, 200, 5);
    live.notes.setSite(kSite);
    QTRY_VERIFY(live.coverage.isAvailable());
    const double missedM2 = live.coverage.missedM2();
    flight.sendUntil(live.flight, 400, 5);
    // Grows by itself, and the user is not told about every calculation.
    double timeS = 400;
    QTRY_VERIFY((flight.sendUntil(live.flight, timeS += 1), live.coverage.missedM2() < missedM2));
    flight.sendUntil(live.flight, recorded.flight.durationS(), 5);
    live.flight.finishLive();
    QTRY_VERIFY(!live.coverage.isBusy());
    QCOMPARE(live.coverage.missedM2(), recorded.coverage.missedM2());
    QCOMPARE(live.coverage.detailedM2(), recorded.coverage.detailedM2());
}

void TestCoverageCheck::elevationFilesChangeTheFrame()
{
    QTemporaryDir folder;
    // One metre down every 10 m to the east.
    QVERIFY(writeElevationFile(folder.path(), {.southDeg = -36, .westDeg = 149}, [](const groundseen::GeoPoint &point) {
        return 500 - (point.longitudeDeg - 149.1652) * 90'791 / 10;
    }));
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    const double flatM2 = check.coverage.detailedM2();
    QVERIFY(!check.coverage.isGroundKnown());

    check.coverage.setElevationFolder(folder.path());
    QVERIFY(check.wait());
    QVERIFY(check.coverage.isGroundKnown());
    QVERIFY(check.coverage.missingElevationFile().isEmpty());
    check.flight.seek(300); // 138 m to the east: the ground is 13.8 m lower
    const QList<QGeoCoordinate> frame = check.coverage.frame();
    QCOMPARE(frame.size(), 4);
    QVERIFY(std::abs(frame[0].distanceTo(frame[3]) - 26.2 * 63.8 / 50) < 1);
    QVERIFY(std::abs(check.coverage.detailedM2() - flatM2) > 100);

    check.coverage.setElevationFolder({});
    QVERIFY(check.wait());
    QVERIFY(!check.coverage.isGroundKnown());
    QCOMPARE(check.coverage.detailedM2(), flatM2);
}

void TestCoverageCheck::missingElevationFileIsNamed()
{
    QTemporaryDir folder;
    Check check;
    check.coverage.setElevationFolder(folder.path());
    QVERIFY(check.open(kSurveyFlight));
    QVERIFY(!check.coverage.isGroundKnown());
    QCOMPARE(check.coverage.missingElevationFile(), QStringLiteral("S36E149.hgt"));
    QVERIFY(check.coverage.isAvailable()); // flat ground is still better than nothing
}

QTEST_GUILESS_MAIN(TestCoverageCheck)
#include "tst_coverage_check.moc"
