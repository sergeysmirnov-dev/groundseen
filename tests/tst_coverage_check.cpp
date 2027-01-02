// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage_fixture.h"
#include "elevation_file.h"
#include "live_flight.h"

#include <QTemporaryDir>
#include <QTimer>

namespace {

double areaOf(const CoverageCheck &coverage)
{
    return coverage.detailedM2() + coverage.coarseM2() + coverage.missedM2();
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
    void siteIsMissingBeforeAnythingIsFilmed();
    void requiredDetailChangesTheResult();
    void unknownCameraDirectionHasToBeConfirmed();
    void enteredViewAngleReplacesTheLog();
    void frameFollowsTheTimeCursor();
    void frameNeedsNoFinishedCalculation();
    void placeKnowsItsMoments();
    void onlyPhotosCountWhenThereAreAny();
    void onlyVideoCountsWhenTheUserSaysSo();
    void videoIsMarkedInTheMoments();
    void lastChangeWins();
    void liveFlightFillsTheMap();
    void longerVideoDoesNotStopTheMap();
    void elevationFilesChangeTheFrame();
    void missingElevationFileIsNamed();
};

void TestCoverageCheck::initTestCase()
{
    useOwnFolder(QStringLiteral("TestCoverageCheck"));
}

void TestCoverageCheck::cleanupTestCase()
{
    removeOwnFolder();
}

void TestCoverageCheck::init()
{
    QVERIFY(removeNotes());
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

void TestCoverageCheck::siteIsMissingBeforeAnythingIsFilmed()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    // The video counts only as far as somebody has watched it, and nobody has.
    check.coverage.setVideoSpans({{.name = {}, .startS = 100, .endS = 200}});
    check.notes.setFilming(FlightNotes::OnlyWatched);
    QVERIFY(check.wait());
    QVERIFY(check.coverage.isAvailable());
    QVERIFY(!check.coverage.coverage().image.isNull());
    QCOMPARE(check.coverage.detailedM2() + check.coverage.coarseM2(), 0.0);
    QVERIFY(std::abs(check.coverage.missedM2() - 400 * 170) < 300);

    // Where nobody knows what the camera saw, nothing is known to be missing.
    QTemporaryDir folder;
    const QString path = folder.filePath("no_camera.tlog");
    QVERIFY(writeLogWithoutCamera(path));
    Check unknown;
    QVERIFY(unknown.open(path));
    unknown.notes.setSite(kSite);
    QVERIFY(unknown.wait());
    QVERIFY(!unknown.coverage.isAvailable());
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

void TestCoverageCheck::frameNeedsNoFinishedCalculation()
{
    Check check;
    QList<QGeoCoordinate> frame;
    connect(&check.flight, &FlightReplay::flightChanged, this, [&] {
        check.flight.seek(300);
        frame = check.coverage.frame();
    });
    QVERIFY(check.open(kSurveyFlight));
    QCOMPARE(frame.size(), 4);
    QVERIFY(std::abs(frame[0].distanceTo(frame[1]) - 46.6) < 0.3);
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

void TestCoverageCheck::onlyVideoCountsWhenTheUserSaysSo()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    QVERIFY(check.wait());
    const double wholeM2 = check.coverage.detailedM2();
    QVERIFY(!check.coverage.videoZone().northWest.isValid());
    check.notes.setFilming(FlightNotes::OnlyVideo);
    QCOMPARE(check.coverage.filming(), FlightNotes::WholeFlight); // there is no video yet
    check.notes.setFilming(FlightNotes::NotChosen);

    // The zone is shown at once, the numbers change only when the user wants it.
    check.coverage.setVideoSpans({{.name = "a.mp4", .startS = 150, .endS = 180}, {.name = "b.mp4", .startS = 190, .endS = 200}});
    QVERIFY(check.wait());
    QCOMPARE(check.coverage.filming(), FlightNotes::WholeFlight);
    QCOMPARE(check.coverage.detailedM2(), wholeM2);
    const CoverageImage zone = check.coverage.videoZone();
    QVERIFY(zone.northWest.isValid());
    QVERIFY(zone.longitudeSpanDeg < check.coverage.coverage().longitudeSpanDeg);
    // The filmed ground is darker, but still readable.
    int insideCount = 0;
    for (int row = 0; row < zone.image.height(); ++row) {
        for (int column = 0; column < zone.image.width(); ++column) {
            const int alpha = qAlpha(zone.image.pixel(column, row));
            insideCount += alpha > 0 && alpha < 128 ? 1 : 0;
        }
    }
    QVERIFY(insideCount > zone.image.width() * zone.image.height() / 4);

    check.notes.setFilming(FlightNotes::OnlyVideo);
    QVERIFY(check.wait());
    QCOMPARE(check.coverage.filming(), FlightNotes::OnlyVideo);
    // Two parts of 90 and 30 m, each longer by a frame of 26 m. The drone flies 10 m south of the site,
    // so only 13.3 m of the width count. One row of cells is 230 m2.
    QVERIFY(std::abs(check.coverage.detailedM2() - (90 + 26 + 30 + 26) * 13.3) < 300);
    QVERIFY(check.coverage.missedM2() > wholeM2 / 2);
    QVERIFY(check.coverage.cameraText().contains("Only the time with a video counts, 0:00:40 of the flight."));

    // Only the first part of it was looked at.
    check.coverage.setWatchedSpans({{.name = "a.mp4", .startS = 150, .endS = 180}});
    QVERIFY(check.wait());
    QVERIFY(std::abs(check.coverage.detailedM2() - (90 + 26 + 30 + 26) * 13.3) < 300);
    check.notes.setFilming(FlightNotes::OnlyWatched);
    QVERIFY(check.wait());
    QVERIFY(std::abs(check.coverage.detailedM2() - (90 + 26) * 13.3) < 300);
    QVERIFY(check.coverage.cameraText().contains("Only the watched part of the video counts, 0:00:30 of 0:00:40."));

    // Only what nobody has looked at stays dark.
    const auto darkCells = [&check] {
        const QImage &image = check.coverage.videoZone().image;
        int count = 0;
        for (int row = 0; row < image.height(); ++row) {
            for (int column = 0; column < image.width(); ++column)
                count += image.pixelColor(column, row).alpha() > 0 && image.pixelColor(column, row).alpha() < 255;
        }
        return count;
    };
    const int darkPart = darkCells();
    const double notWatchedM2 = check.coverage.notWatchedM2();
    QVERIFY(darkPart > 0 && notWatchedM2 > 0);
    check.coverage.setWatchedSpans({});
    // The watched part of the site, 116 of 13.3 m.
    QTRY_VERIFY(check.coverage.notWatchedM2() > notWatchedM2 + 1200);
    QVERIFY(darkCells() > darkPart);

    check.coverage.setVideoSpans({});
    QVERIFY(check.wait());
    QCOMPARE(check.coverage.detailedM2(), wholeM2);
    QVERIFY(!check.coverage.videoZone().northWest.isValid());
}

void TestCoverageCheck::videoIsMarkedInTheMoments()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    const auto momentWith = [&check](double startS, double endS) {
        check.coverage.setVideoSpans({{.name = "a.mp4", .startS = startS, .endS = endS}});
        if (!check.wait())
            return MomentItem{};
        check.coverage.selectPlace(place(0, -100)); // passed at 193 s
        return check.coverage.place().moments.value(0);
    };
    MomentItem moment = momentWith(180, 200);
    QVERIFY(moment.onVideo);
    QCOMPARE(moment.videoS, moment.bestS);

    // The recording stops when the place has just appeared.
    const double lateS = moment.startS + 0.5;
    moment = momentWith(180, lateS);
    QVERIFY(moment.onVideo);
    QVERIFY(std::abs(moment.bestS - 193) < 0.5);
    QVERIFY(moment.videoS >= moment.startS && moment.videoS <= lateS);

    QVERIFY(!momentWith(100, 150).onVideo);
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

    // What was known about the first flight is not news, but the second one has to tell it again.
    bool anglesShown = false;
    connect(&live.coverage, &CoverageCheck::flightChanged, &live.coverage,
            [&] { anglesShown = live.coverage.anglesInLog(); });
    LiveFlight second(kSurveyFlight);
    live.flight.startLive();
    QVERIFY(!anglesShown);
    second.sendUntil(live.flight, 10, 1);
    QVERIFY(anglesShown);
}

void TestCoverageCheck::longerVideoDoesNotStopTheMap()
{
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    TimelineSpan video{.name = "camera.ts", .startS = 0, .endS = 100};
    check.coverage.setVideoSpans({video});
    QVERIFY(check.wait());
    const QImage zone = check.coverage.videoZone().image;
    QVERIFY(!zone.isNull());
    // It is longer before any calculation can end.
    QTimer camera;
    connect(&camera, &QTimer::timeout, &check.coverage, [&] {
        video.endS += 0.1;
        check.coverage.setVideoSpans({video});
    });
    camera.start(0);
    QTRY_VERIFY(check.coverage.videoZone().image != zone);
    QVERIFY(!check.coverage.isBusy());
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
    QVERIFY(std::abs(check.flight.heightAboveGroundM() - check.flight.altitudeM() - 13.8) < 1);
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
