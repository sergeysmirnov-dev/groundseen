// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "elevation_file.h"
#include "live_flight.h"
#include "models/route_heights.h"

#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

namespace {

const QString kFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");
constexpr groundseen::ElevationSquare kSquare{.southDeg = -36, .westDeg = 149};

// Metres east and north of the takeoff point in the recording.
QGeoCoordinate at(double eastM, double northM)
{
    return QGeoCoordinate(-35.3633 + northM / 111'195, 149.1652 + eastM / 90'690);
}

// 500 m above the sea at that point and one metre more every 10 m to the east.
double hillside(const groundseen::GeoPoint &place)
{
    return 500 + (place.longitudeDeg - 149.1652) * 90'690 / 10;
}

bool near(double value, double expected)
{
    return std::abs(value - expected) < 1.5; // the file has whole metres
}

} // namespace

class TestRouteHeights : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void slopeIsTakenIntoAccount();
    void lowAndHighPlacesAreReported();
    void nothingIsSaidWithoutFiles();
    void missingFileIsNamed();
    void liveDroneShowsWhereItTookOff();
};

void TestRouteHeights::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestRouteHeights-") + QDir(QCoreApplication::applicationDirPath()).dirName());
    cleanup();
}

void TestRouteHeights::cleanup()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestRouteHeights::slopeIsTakenIntoAccount()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, hillside));
    FlightPlan plan;
    RouteHeights heights;
    heights.setPlan(&plan);
    heights.setElevationFolder(folder.path());
    QVERIFY(!heights.isKnown());

    plan.setRoutePath({at(0, 0), at(100, 0), at(200, 0)});
    QTRY_VERIFY(heights.isKnown());
    QVERIFY(!heights.isTakeoffKnown());
    QCOMPARE(heights.pointsM().size(), 3);
    QVERIFY(near(heights.pointsM()[0], 40));
    QVERIFY(near(heights.pointsM()[2], 20));
    QVERIFY(near(heights.lowestM(), 20));
    QVERIFY(near(heights.highestM(), 40));
    QVERIFY(heights.problems().isEmpty());

    plan.setHeightM(60); // no file has to be read for this
    QVERIFY(near(heights.pointsM()[2], 40));
}

void TestRouteHeights::lowAndHighPlacesAreReported()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, hillside));
    FlightPlan plan;
    plan.setRoutePath({at(0, 0), at(300, 0)});
    RouteHeights heights;
    heights.setPlan(&plan);
    heights.setElevationFolder(folder.path());
    QTRY_VERIFY(heights.isKnown());
    QCOMPARE(heights.problems().size(), 1); // 10 m are left at the end

    plan.setPointHeight(1, 25);
    QCOMPARE(heights.problems().size(), 1); // now it would hit the ground
    plan.setPointHeight(1, 60);
    QVERIFY(heights.problems().isEmpty());

    // 110 m above the takeoff point, but the ground here is 30 m lower.
    plan.setRoutePath({at(0, 0), at(-300, 0)});
    plan.setPointHeight(1, 110);
    QTRY_COMPARE(heights.problems().size(), 1);
    QVERIFY(plan.problems().isEmpty());
}

void TestRouteHeights::nothingIsSaidWithoutFiles()
{
    FlightPlan plan;
    plan.setRoutePath({at(0, 0), at(300, 0)});
    RouteHeights heights;
    heights.setPlan(&plan);
    QTest::qWait(50);
    QVERIFY(!heights.isKnown());
    QVERIFY(heights.missingFile().isEmpty());
    QVERIFY(heights.problems().isEmpty());
}

void TestRouteHeights::missingFileIsNamed()
{
    QTemporaryDir folder;
    FlightPlan plan;
    plan.setRoutePath({at(0, 0), at(300, 0)});
    RouteHeights heights;
    heights.setPlan(&plan);
    heights.setElevationFolder(folder.path());
    QTRY_COMPARE(heights.missingFile(), QStringLiteral("S36E149.hgt"));
    QVERIFY(!heights.isKnown());
}

void TestRouteHeights::liveDroneShowsWhereItTookOff()
{
    QTemporaryDir folder;
    QVERIFY(writeElevationFile(folder.path(), kSquare, hillside));
    FlightPlan plan;
    plan.setRoutePath({at(300, 0), at(300, 100)});
    FlightReplay replay;
    RouteHeights heights;
    heights.setPlan(&plan);
    heights.setFlight(&replay);
    heights.setElevationFolder(folder.path());
    QTRY_VERIFY(heights.isKnown());
    QVERIFY(near(heights.pointsM()[0], 40));

    LiveFlight flight(kFlight);
    replay.startLive();
    flight.sendUntil(replay, 5);
    QVERIFY(heights.isTakeoffKnown());
    // The first point is 30 m higher than the place where the drone stands.
    QTRY_VERIFY(heights.isKnown() && near(heights.pointsM()[0], 10));
    replay.finishLive();
    QVERIFY(!heights.isTakeoffKnown());
}

QTEST_GUILESS_MAIN(TestRouteHeights)
#include "tst_route_heights.moc"
