// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage_fixture.h"
#include "elevation_file.h"
#include "live_flight.h"

#include <QTemporaryDir>

namespace {

// A part of the survey flight, flown again on the next day.
bool writeNextDay(const QString &path, double fromS, double toS)
{
    return copyLog(kSurveyFlight, path, [=](std::vector<groundseen::ReceivedMessage> &messages) {
        const std::int64_t startUs = messages.front().timestampUs;
        std::erase_if(messages, [=](const groundseen::ReceivedMessage &received) {
            const double timeS = double(received.timestampUs - startUs) / 1e6;
            return timeS < fromS || timeS > toS;
        });
        for (groundseen::ReceivedMessage &received : messages)
            received.timestampUs += 24 * 3600 * std::int64_t(1'000'000);
    });
}

bool writeFarAway(const QString &path)
{
    return copyLog(kSurveyFlight, path, [](std::vector<groundseen::ReceivedMessage> &messages) {
        for (groundseen::ReceivedMessage &received : messages) {
            mavlink_message_t &message = received.message;
            if (message.msgid != MAVLINK_MSG_ID_GLOBAL_POSITION_INT)
                continue;
            mavlink_global_position_int_t position;
            mavlink_msg_global_position_int_decode(&message, &position);
            position.lat += 3'000'000; // 33 km
            mavlink_msg_global_position_int_encode(message.sysid, message.compid, &message, &position);
        }
    });
}

QList<int> statesOf(const CoverageCheck &coverage)
{
    QList<int> states;
    for (const AddedFlightItem &flight : coverage.addedFlights())
        states.append(flight.state);
    return states;
}

} // namespace

// Several flights over one site are counted together.
class TestAddedFlights : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void addedFlightClosesTheGap();
    void addedFlightCountsOnlyItsVideo();
    void siteComesWithTheAddedFlight();
    void sameGroundUnderBothFlights();
    void flightThatIsNotCountedSaysWhy();
    void cameraDirectionIsTakenFromTheOpenFlight();
    void liveFlightContinuesTheFirstOne();
};

void TestAddedFlights::initTestCase()
{
    useOwnFolder(QStringLiteral("TestAddedFlights"));
    QLocale::setDefault(QLocale(QLocale::English));
}

void TestAddedFlights::cleanupTestCase()
{
    removeOwnFolder();
}

void TestAddedFlights::init()
{
    QVERIFY(removeNotes());
}

void TestAddedFlights::addedFlightClosesTheGap()
{
    QTemporaryDir folder;
    const QString again = folder.filePath("again.tlog");
    QVERIFY(writeNextDay(again, 800, 900)); // over the planted gap, with the camera down
    QVERIFY(copyLog(again, folder.filePath("again2.tlog"), [](auto &messages) {
        const auto down = std::ranges::find_if(messages, [](const groundseen::ReceivedMessage &received) {
            return received.message.msgid == MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS;
        })->message;
        for (groundseen::ReceivedMessage &received : messages) {
            if (received.message.msgid == MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS)
                received.message = down;
        }
    }));
    const QUrl refilmed = QUrl::fromLocalFile(folder.filePath("again2.tlog"));
    {
        Check check;
        QVERIFY(check.open(kSurveyFlight));
        check.notes.setSite(kSite);
        QVERIFY(check.wait());
        QCOMPARE(check.coverage.gaps().size(), 2);
        const double missedM2 = check.coverage.missedM2();

        check.coverage.addFlights({refilmed});
        QVERIFY(check.wait());
        QCOMPARE(statesOf(check.coverage), QList<int>{AddedFlights::Counted});
        QCOMPARE(check.coverage.gaps().size(), 1); // the lost link
        QVERIFY(check.coverage.gaps()[0].coordinate.distanceTo(place(-159, 20)) < 3);
        QVERIFY(std::abs(missedM2 - check.coverage.missedM2() - 73.4 * 33.4) < 150);
        QVERIFY(check.coverage.cameraText().contains("again2.tlog of 13 May 2026"));

        check.coverage.selectPlace(place(130, 60));
        const QList<MomentItem> moments = check.coverage.place().moments;
        QCOMPARE(moments.size(), 1);
        QCOMPARE(moments[0].flightName, QStringLiteral("again2.tlog"));
        // At 848 s of the first flight. The second log begins at 800 s.
        QVERIFY(std::abs(moments[0].bestS - 48) < 1);
    }
    // The choice is saved.
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    QCOMPARE(statesOf(check.coverage), QList<int>{AddedFlights::Counted});
    QCOMPARE(check.coverage.gaps().size(), 1);
    check.coverage.removeFlight(0);
    QVERIFY(check.wait());
    QCOMPARE(check.coverage.gaps().size(), 2);
}

void TestAddedFlights::addedFlightCountsOnlyItsVideo()
{
    QTemporaryDir folder;
    const QString next = folder.filePath("next.tlog");
    QVERIFY(writeNextDay(next, 100, 300));
    const auto momentCount = [&next] {
        Check check;
        if (!check.open(kSurveyFlight))
            return qsizetype(-1);
        check.coverage.addFlights({QUrl::fromLocalFile(next)});
        if (!check.wait())
            return qsizetype(-1);
        check.coverage.selectPlace(place(0, -100)); // passed at 193 s, 93 s of the added flight
        return check.coverage.place().moments.size();
    };
    QCOMPARE(momentCount(), 2);
    const auto saveVideo = [&next](double startS, double endS) {
        Check check;
        QVERIFY(check.open(next));
        check.notes.setVideos({{.path = "gone.mp4", .startS = startS, .endS = endS}});
        check.notes.setFilming(FlightNotes::OnlyVideo);
    };
    saveVideo(10, 50);
    QCOMPARE(momentCount(), 1);
    saveVideo(80, 120);
    QCOMPARE(momentCount(), 2);
}

void TestAddedFlights::siteComesWithTheAddedFlight()
{
    QTemporaryDir folder;
    const QString again = folder.filePath("again.tlog");
    QVERIFY(writeNextDay(again, 0, 200));
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    QVERIFY(check.open(again));
    QVERIFY(check.notes.site().isEmpty());
    check.coverage.addFlights({QUrl::fromLocalFile(kSurveyFlight)});
    QVERIFY(check.wait());
    QCOMPARE(check.notes.site(), kSite);
    QCOMPARE(check.coverage.gaps().size(), 2);

    // The user does not want it back after it was removed.
    check.notes.setSite({});
    QVERIFY(check.open(kSurveyFlight));
    QVERIFY(check.open(again));
    QVERIFY(check.notes.site().isEmpty());
}

void TestAddedFlights::sameGroundUnderBothFlights()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), {.southDeg = -36, .westDeg = 149}, [](const groundseen::GeoPoint &point) {
        return 500 - (point.longitudeDeg - 149.1652) * 90'791 / 10;
    }));
    const QString again = folder.filePath("again.tlog");
    QVERIFY(writeNextDay(again, 0, 1122));
    Check check;
    check.coverage.setElevationFolder(folder.path());
    QVERIFY(check.open(kSurveyFlight));
    check.notes.setSite(kSite);
    QVERIFY(check.wait());
    const double detailedM2 = check.coverage.detailedM2();
    check.coverage.addFlights({QUrl::fromLocalFile(again)});
    QVERIFY(check.wait());
    QCOMPARE(statesOf(check.coverage), QList<int>{AddedFlights::Counted});
    QVERIFY(check.coverage.isGroundKnown());
    QCOMPARE(check.coverage.detailedM2(), detailedM2);
    check.coverage.selectPlace(place(0, -100));
    QCOMPARE(check.coverage.place().moments.size(), 2);
}

void TestAddedFlights::flightThatIsNotCountedSaysWhy()
{
    QTemporaryDir folder;
    const QString noCamera = folder.filePath("no_camera.tlog");
    const QString farAway = folder.filePath("far.tlog");
    QVERIFY(writeLogWithoutCamera(noCamera));
    QVERIFY(writeFarAway(farAway));
    Check check;
    QVERIFY(check.open(kSurveyFlight));
    const double detailedM2 = check.coverage.detailedM2();
    QList<QUrl> files;
    for (const QString &path : {folder.filePath("missing.tlog"), kSurveyFlight, noCamera, farAway})
        files.append(QUrl::fromLocalFile(path));
    check.coverage.addFlights(files);
    QVERIFY(check.wait());
    QCOMPARE(statesOf(check.coverage),
             (QList<int>{AddedFlights::Unreadable, AddedFlights::SameFlight, AddedFlights::NoCameraAngles,
                         AddedFlights::TooFar}));
    QCOMPARE(check.coverage.detailedM2(), detailedM2);
}

void TestAddedFlights::cameraDirectionIsTakenFromTheOpenFlight()
{
    QTemporaryDir folder;
    const QString first = folder.filePath("first.tlog");
    const QString again = folder.filePath("again.tlog");
    QVERIFY(writeLogWithoutCamera(first));
    QVERIFY(copyLog(first, again, [](auto &messages) {
        for (groundseen::ReceivedMessage &received : messages)
            received.timestampUs += 1'000'000'000;
    }));
    Check check;
    QVERIFY(check.open(first));
    check.coverage.setHorizontalFovDeg(50);
    check.coverage.addFlights({QUrl::fromLocalFile(again)});
    QVERIFY(check.wait());
    QCOMPARE(statesOf(check.coverage), QList<int>{AddedFlights::NoCameraAngles});
    check.notes.setCameraDirection(FlightNotes::StraightDown);
    QVERIFY(check.wait());
    QCOMPARE(statesOf(check.coverage), QList<int>{AddedFlights::Counted});
    check.coverage.selectPlace(place(0, -100));
    QCOMPARE(check.coverage.place().moments.size(), 2);
}

void TestAddedFlights::liveFlightContinuesTheFirstOne()
{
    QTemporaryDir folder;
    const QString first = folder.filePath("first.tlog");
    QVERIFY(writeNextDay(first, 0, 400));
    Check check;
    QVERIFY(check.open(first));
    check.notes.setSite(kSite);
    QVERIFY(check.wait());
    const double filmedM2 = check.coverage.detailedM2();

    LiveFlight flight(kSurveyFlight);
    check.flight.startLive();
    flight.sendUntil(check.flight, 10); // still climbing at the start
    check.coverage.addFlights({QUrl::fromLocalFile(first)});
    QTRY_COMPARE(check.notes.site(), kSite);
    QVERIFY(check.wait());
    QCOMPARE(check.coverage.addedFlights()[0].startText, QStringLiteral("13 May 2026, 10:30 UTC"));
    QVERIFY(check.coverage.detailedM2() >= filmedM2);
    flight.sendUntil(check.flight, 700, 5);
    check.flight.finishLive();
    QVERIFY(check.wait());
    QVERIFY(check.coverage.detailedM2() > 1.5 * filmedM2);
}

QTEST_GUILESS_MAIN(TestAddedFlights)
#include "tst_added_flights.moc"
