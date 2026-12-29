// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_plan.h"

#include <QDir>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

namespace {

const QList<QGeoCoordinate> kPath{{44.8, 20.4}, {44.801, 20.4}, {44.801, 20.401}};
const QList<QGeoCoordinate> kFence{{44.799, 20.399}, {44.802, 20.399}, {44.802, 20.402}, {44.799, 20.402}};

QDir dataFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
}

} // namespace

class TestFlightPlan : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void planComesBack();
    void brokenPlanIsKeptAside();
    void addedPointsKeepTheOthers();
    void pointsAreMovedAndRemoved();
    void impossibleValuesAreRefused();
    void goodPlanHasNoProblems();
    void highPointsAreReported();
    void pointsOutsideTheFenceAreReported();
    void crossedFenceIsReported();
    void lengthFollowsThePoints();
    void waysFromAndToHomeCount();
    void waysAcrossTheFenceAreReported();
    void linesAreMeasuredAndSaved();
    void namesStandInTheMiddle();
};

void TestFlightPlan::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestFlightPlan-") + QDir(QCoreApplication::applicationDirPath()).dirName());
}

void TestFlightPlan::cleanupTestCase()
{
    dataFolder().removeRecursively();
}

void TestFlightPlan::init()
{
    dataFolder().removeRecursively();
}

void TestFlightPlan::planComesBack()
{
    {
        FlightPlan plan;
        QVERIFY(plan.route().isEmpty());
        QVERIFY(plan.returnsHome());
        plan.setRoutePath(kPath);
        plan.setPointHeight(1, 55);
        plan.setSpeedMps(6);
        plan.setReturnsHome(false);
        plan.setFence(kFence);
        QCOMPARE(plan.errorText(), QString());
    }
    const FlightPlan plan;
    QCOMPARE(plan.routePath(), kPath);
    QCOMPARE(plan.route()[1].heightM, 55.0);
    QCOMPARE(plan.speedMps(), 6.0);
    QVERIFY(!plan.returnsHome());
    QCOMPARE(plan.fence(), kFence);
}

void TestFlightPlan::brokenPlanIsKeptAside()
{
    dataFolder().mkpath(".");
    QFile file(dataFolder().filePath("plan.json"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{ \"route\": [[44.8");
    file.close();
    FlightPlan plan;
    QVERIFY(plan.route().isEmpty());
    QVERIFY(!plan.errorText().isEmpty());
    plan.setRoutePath(kPath);
    QVERIFY(plan.errorText().isEmpty());
    QVERIFY(dataFolder().exists("plan.json.broken"));
}

void TestFlightPlan::addedPointsKeepTheOthers()
{
    FlightPlan plan;
    plan.setRoutePath(kPath.first(2));
    plan.setPointHeight(0, 70);
    plan.setRoutePath(kPath);
    QCOMPARE(plan.route().size(), 3);
    QCOMPARE(plan.route()[0].heightM, 70.0);
    QCOMPARE(plan.route()[2].heightM, plan.heightM());
    plan.setHeightM(50);
    for (const RoutePointItem &point : plan.route())
        QCOMPARE(point.heightM, 50.0);
}

void TestFlightPlan::pointsAreMovedAndRemoved()
{
    FlightPlan plan;
    plan.setRoutePath(kPath);
    plan.movePoint(1, QGeoCoordinate(44.805, 20.405));
    QCOMPARE(plan.route()[1].coordinate, QGeoCoordinate(44.805, 20.405));
    plan.removePoint(0);
    QCOMPARE(plan.route().size(), 2);
    QCOMPARE(plan.route()[0].coordinate, QGeoCoordinate(44.805, 20.405));
    plan.removePoint(5);
    plan.movePoint(-1, kPath[0]);
    plan.movePoint(0, QGeoCoordinate());
    QCOMPARE(plan.route().size(), 2);
    QVERIFY(plan.route()[0].coordinate.isValid());
}

void TestFlightPlan::impossibleValuesAreRefused()
{
    FlightPlan plan;
    plan.setHeightM(qQNaN());
    QCOMPARE(plan.heightM(), 2.0);
    plan.setSpeedMps(-5);
    QCOMPARE(plan.speedMps(), 0.0);
    plan.setSpeedMps(500);
    QCOMPARE(plan.speedMps(), 30.0);
    plan.setFence(kFence.first(2));
    QVERIFY(plan.fence().isEmpty());
}

void TestFlightPlan::goodPlanHasNoProblems()
{
    FlightPlan plan;
    plan.setRoutePath(kPath);
    plan.setFence(kFence);
    QVERIFY(plan.problems().isEmpty());
}

void TestFlightPlan::highPointsAreReported()
{
    FlightPlan plan;
    plan.setRoutePath(kPath);
    plan.setPointHeight(2, 121);
    QCOMPARE(plan.problems().size(), 1);
    QVERIFY(plan.problems().first().endsWith(": 3"));
    plan.setHeightLimitM(150);
    QVERIFY(plan.problems().isEmpty());
}

void TestFlightPlan::pointsOutsideTheFenceAreReported()
{
    FlightPlan plan;
    plan.setFence(kFence);
    plan.setRoutePath({kPath[0], {44.81, 20.4}, {44.81, 20.41}});
    QCOMPARE(plan.problems().size(), 1);
    QVERIFY(plan.problems().first().endsWith(": 2, 3"));
}

void TestFlightPlan::crossedFenceIsReported()
{
    FlightPlan plan;
    // Shaped like the letter U, with the points in its two arms.
    plan.setFence({{44.8, 20.4}, {44.81, 20.4}, {44.81, 20.402}, {44.802, 20.402}, {44.802, 20.408},
                   {44.81, 20.408}, {44.81, 20.41}, {44.8, 20.41}});
    plan.setRoutePath({{44.808, 20.401}, {44.808, 20.409}});
    QCOMPARE(plan.problems().size(), 1);
    QVERIFY(plan.problems().first().endsWith(": 1"));
    plan.setRoutePath({{44.808, 20.401}, {44.801, 20.401}, {44.801, 20.409}, {44.808, 20.409}});
    QVERIFY(plan.problems().isEmpty());
}

void TestFlightPlan::lengthFollowsThePoints()
{
    FlightPlan plan;
    QCOMPARE(plan.lengthM(), 0.0);
    plan.setRoutePath(kPath);
    QVERIFY(std::abs(plan.lengthM() - (111.2 + 78.9)) < 1);
}

void TestFlightPlan::waysFromAndToHomeCount()
{
    const QGeoCoordinate home(44.799, 20.4);
    FlightPlan plan;
    plan.setHome(home);
    plan.setStart(home);
    QVERIFY(plan.wayThere().isEmpty());
    QCOMPARE(plan.lengthM(), 0.0);

    QSignalSpy routeChanged(&plan, &FlightPlan::routeChanged);
    plan.setRoutePath(kPath);
    QCOMPARE(plan.wayThere(), (QList<QGeoCoordinate>{home, kPath.first()}));
    QCOMPARE(plan.wayBack(), (QList<QGeoCoordinate>{kPath.last(), home}));
    QVERIFY(std::abs(plan.lengthM() - (111.2 + 111.2 + 78.9 + 236.0)) < 1);

    plan.setReturnsHome(false);
    QVERIFY(plan.wayBack().isEmpty());
    // The drone is already in the air. That does not change what is saved.
    routeChanged.clear();
    plan.setStart(kPath.first());
    QVERIFY(std::abs(plan.lengthM() - (111.2 + 78.9)) < 1);
    QCOMPARE(routeChanged.count(), 0);

    // The open flight was in another country.
    plan.setStart({48, 11});
    QVERIFY(plan.wayThere().isEmpty());
}

void TestFlightPlan::waysAcrossTheFenceAreReported()
{
    FlightPlan plan;
    plan.setReturnsHome(false);
    // The letter U again: home in the left arm, the route in the right one.
    plan.setFence({{44.8, 20.4}, {44.81, 20.4}, {44.81, 20.402}, {44.802, 20.402}, {44.802, 20.408},
                   {44.81, 20.408}, {44.81, 20.41}, {44.8, 20.41}});
    plan.setRoutePath({{44.808, 20.409}, {44.801, 20.409}});
    QVERIFY(plan.problems().isEmpty());
    plan.setStart({44.808, 20.401});
    plan.setHome({44.808, 20.401});
    QCOMPARE(plan.problems(), QStringList{"The way to the first point crosses the fence."});
    plan.setRoutePath({{44.801, 20.401}, {44.801, 20.409}, {44.808, 20.409}});
    QVERIFY(plan.problems().isEmpty());
    plan.setReturnsHome(true);
    QCOMPARE(plan.problems(), QStringList{"The way home crosses the fence."});

    plan.setStart({44.82, 20.401});
    plan.setHome({44.82, 20.401});
    QCOMPARE(plan.problems(), QStringList{"The takeoff place is outside the fence."});
}

void TestFlightPlan::linesAreMeasuredAndSaved()
{
    {
        FlightPlan plan;
        plan.addLine(kPath, " Road ");
        plan.addLine(kPath, "Field", true);
        plan.addLine(kPath.first(1));
        plan.addLine(kPath.first(2), "two corners are not an area", true);
        plan.addLine(kPath);
        QCOMPARE(plan.lines().size(), 3);
        QCOMPARE(plan.lines()[2].name, "Line 1");
        plan.addLine(kPath);
        QCOMPARE(plan.lines()[3].name, "Line 2");
        plan.closeLine(3);
        QVERIFY(plan.lines()[3].closed);
        plan.removeLine(3);
        plan.renameLine(2, "Pipe");
        plan.removeLine(9);
    }
    FlightPlan plan;
    QCOMPARE(plan.lines().size(), 3);
    QCOMPARE(plan.lines()[0].name, "Road");
    QCOMPARE(plan.lines()[2].name, "Pipe");
    QVERIFY(std::abs(plan.lines()[0].lengthM() - (111.2 + 78.9)) < 1);
    // The border of an area includes the way back to the first corner.
    QVERIFY(plan.lines()[1].closed);
    QVERIFY(std::abs(plan.lines()[1].lengthM() - (111.2 + 78.9 + 136.3)) < 1);
    plan.removeLine(0);
    QCOMPARE(plan.lines()[0].name, "Field");
}

void TestFlightPlan::namesStandInTheMiddle()
{
    // Metres from a corner of the plan.
    const auto at = [](double eastM, double northM) {
        return QGeoCoordinate(47 + northM / 111'320, 8 + eastM / (111'320 * std::cos(qDegreesToRadians(47.0))));
    };
    const auto name = [](const QList<QGeoCoordinate> &path, bool closed) {
        return PlanLineItem{.name = "A", .path = path, .closed = closed}.namePlace();
    };
    QVERIFY(name({at(0, 0), at(30, 0), at(30, 100)}, false).distanceTo(at(30, 35)) < 0.5);
    QVERIFY(name({at(0, 0), at(80, 0), at(80, 40), at(0, 40)}, true).distanceTo(at(40, 20)) < 0.5);
    // The centre of a horseshoe is outside, its name stands in one of the sides.
    QVERIFY(name({at(0, 0), at(100, 0), at(100, 100), at(70, 100), at(70, 10), at(20, 10), at(20, 100), at(0, 100)}, true)
                .distanceTo(at(85, 43)) < 5);
    const PlanLineItem field{.path = {at(0, 0), at(80, 0), at(80, 40), at(0, 40)}, .closed = true};
    QVERIFY(std::abs(field.areaM2() - 3200) < 10);
    QCOMPARE((PlanLineItem{.path = field.path}.areaM2()), 0.0);
    // Nothing to divide by.
    QCOMPARE(name({at(0, 0), at(50, 0), at(100, 0)}, true), at(0, 0));
    QCOMPARE(name({at(5, 5), at(5, 5)}, false), at(5, 5));
    QVERIFY(!name({}, false).isValid());
}

QTEST_GUILESS_MAIN(TestFlightPlan)
#include "tst_flight_plan.moc"
