// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/plan_files.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QString kSurveyFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");
const QList<QGeoCoordinate> kPath{{44.8, 20.4}, {44.801, 20.4}, {44.801, 20.401}};

const QList<GeoShape> kShapes{
    {.type = GeoShape::Point, .name = "Tower", .note = "<b>old</b> & rusty", .path = {{44.8, 20.4}}},
    {.type = GeoShape::Line, .name = "Дорога", .path = kPath},
    {.type = GeoShape::Area, .name = "Field", .role = "fence", .path = kPath},
    {.type = GeoShape::Line, .role = "route", .path = {{44.8, 20.4, 30}, {-44.8, -20.4, 45.5}}},
};

struct Desk {
    FlightReplay flight;
    FlightNotes notes;
    FlightPlan plan;
    PlanFiles files;
    QTemporaryDir folder;

    Desk()
    {
        notes.setFlight(&flight);
        files.setProperty("plan", QVariant::fromValue(&plan));
        files.setProperty("notes", QVariant::fromValue(&notes));
    }

    bool openFlight()
    {
        flight.open(QUrl::fromLocalFile(kSurveyFlight));
        return QTest::qWaitFor([this] { return !flight.isLoading(); }) && flight.isLoaded();
    }

    QUrl write(const QString &name, const QByteArray &content)
    {
        QFile file(folder.filePath(name));
        if (file.open(QIODevice::WriteOnly))
            file.write(content);
        return QUrl::fromLocalFile(file.fileName());
    }
};

} // namespace

class TestPlanFiles : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void shapesSurviveBothFormats();
    void otherGeoJsonIsRead();
    void otherKmlIsRead();
    void damagedFilesAreHarmless();
    void everythingComesBack_data();
    void everythingComesBack();
    void nothingIsReplaced();
    void placesNeedAFlight();
    void problemsAreExplained();

private:
    QDir dataFolder() const
    {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    }
};

void TestPlanFiles::initTestCase()
{
    QLocale::setDefault(QLocale::English);
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestPlanFiles-") + QDir(QCoreApplication::applicationDirPath()).dirName());
}

void TestPlanFiles::cleanupTestCase()
{
    dataFolder().removeRecursively();
}

void TestPlanFiles::init()
{
    dataFolder().removeRecursively();
}

void TestPlanFiles::shapesSurviveBothFormats()
{
    QCOMPARE(fromGeoJson(toGeoJson(kShapes)), kShapes);
    QCOMPARE(fromKml(toKml(kShapes)), kShapes);
}

void TestPlanFiles::otherGeoJsonIsRead()
{
    const auto bare = fromGeoJson(R"({"type":"Point","coordinates":[20.4,44.8]})");
    QVERIFY(bare && bare->size() == 1);
    QCOMPARE(bare->first().path.first(), QGeoCoordinate(44.8, 20.4));

    const auto parts = fromGeoJson(R"({"type":"Feature","properties":null,"geometry":{"type":"GeometryCollection",
        "geometries":[{"type":"MultiPoint","coordinates":[[1,2],[3,4]]},
        {"type":"MultiPolygon","coordinates":[[[[0,0],[1,0],[1,1],[0,0]],[[0.1,0.1],[0.2,0.1],[0.2,0.2],[0.1,0.1]]]]},
        {"type":"MultiLineString","coordinates":[[[0,0],[1,1]],[[2,2],[3,3]]]}]}})");
    QVERIFY(parts && parts->size() == 5);
    QCOMPARE((*parts)[2].type, GeoShape::Area);
    QCOMPARE((*parts)[2].path.size(), 3); // the outer border without the repeated corner
}

void TestPlanFiles::otherKmlIsRead()
{
    const auto shapes = fromKml(R"(<?xml version="1.0"?><kml xmlns="http://earth.google.com/kml/2.1"><Document><Folder>
        <Placemark><Style><LineStyle/></Style><MultiGeometry>
          <Polygon><outerBoundaryIs><LinearRing><coordinates>
             20.4,44.8,0
             20.5,44.8,0 20.5,44.9,0
             20.4,44.8,0 </coordinates></LinearRing></outerBoundaryIs>
           <innerBoundaryIs><LinearRing><coordinates>20.41,44.81 20.42,44.81 20.42,44.82</coordinates></LinearRing></innerBoundaryIs>
          </Polygon>
          <Point><coordinates>20.4,44.8</coordinates></Point></MultiGeometry>
          <name>Late name</name></Placemark></Folder></Document></kml>)");
    QVERIFY(shapes && shapes->size() == 2);
    QCOMPARE((*shapes)[0].name, "Late name");
    QCOMPARE((*shapes)[0].path.size(), 3);
    QCOMPARE((*shapes)[1].path.first(), QGeoCoordinate(44.8, 20.4));
}

void TestPlanFiles::damagedFilesAreHarmless()
{
    QVERIFY(!fromGeoJson("not json"));
    QVERIFY(!fromGeoJson("[]"));
    QVERIFY(!fromKml("<html><body/></html>"));
    QVERIFY(!fromKml(""));
    const auto broken = fromGeoJson(R"({"type":"FeatureCollection","features":[1,null,{},
        {"geometry":{"type":"Point","coordinates":["a",5]}},
        {"geometry":{"type":"Point","coordinates":[20,500]}},
        {"geometry":{"type":"LineString","coordinates":[[1,2],[3]]}},
        {"geometry":{"type":"Polygon","coordinates":[]}}]})");
    QVERIFY(broken && broken->isEmpty());

    const QByteArray json = toGeoJson(kShapes);
    const QByteArray kml = toKml(kShapes);
    for (qsizetype size = 0; size < json.size(); ++size)
        (void) fromGeoJson(json.first(size));
    for (qsizetype size = 0; size < kml.size(); ++size)
        (void) fromKml(kml.first(size));
}

void TestPlanFiles::everythingComesBack_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("GeoJSON") << "plan.geojson";
    QTest::newRow("KML") << "plan.KML";
}

void TestPlanFiles::everythingComesBack()
{
    QFETCH(const QString, name);
    Desk desk;
    QVERIFY(desk.openFlight());
    desk.plan.setRoutePath(kPath);
    desk.plan.setPointHeight(1, 77);
    desk.plan.setFence(kPath);
    desk.plan.addLine(kPath, "Road");
    desk.notes.setSite(kPath);
    desk.notes.addMarker(kPath[0], 12, "Roof", "check");
    const groundseen::Route route = desk.plan.plannedRoute();
    const QUrl file = QUrl::fromLocalFile(desk.folder.filePath(name));
    QCOMPARE(desk.files.save(file), QStringLiteral("Saved: 5 shape(s)."));

    desk.plan.clearRoute();
    desk.plan.setFence({});
    desk.plan.removeLine(0);
    desk.notes.setSite({});
    desk.notes.removeMarker(0);
    const QSignalSpy opened(&desk.files, &PlanFiles::opened);
    QCOMPARE(desk.files.open(file), QStringLiteral("Added: 5 shape(s)."));
    QCOMPARE(opened.count(), 1);
    QCOMPARE(desk.plan.plannedRoute(), route);
    QCOMPARE(desk.plan.fence(), kPath);
    QCOMPARE(desk.plan.lines().size(), 1);
    QCOMPARE(desk.plan.lines()[0].name, "Road");
    QCOMPARE(desk.notes.site(), kPath);
    QCOMPARE(desk.notes.markers().size(), 1);
    QCOMPARE(desk.notes.markers()[0].note, "check");
}

void TestPlanFiles::nothingIsReplaced()
{
    Desk desk;
    const QList<QGeoCoordinate> own{{10, 10}, {11, 10}, {11, 11}};
    desk.plan.setRoutePath(own);
    desk.plan.setFence(own);
    desk.files.open(desk.write("shapes.geojson", toGeoJson(kShapes)));
    QCOMPARE(desk.plan.routePath(), own);
    QCOMPARE(desk.plan.fence(), own);
    QCOMPARE(desk.plan.lines().size(), 3);
}

void TestPlanFiles::placesNeedAFlight()
{
    Desk desk;
    const QString text = desk.files.open(desk.write("shapes.geojson", toGeoJson(kShapes.first(2))));
    QVERIFY(text.contains("Added: 1"));
    QVERIFY(text.contains("Not added: 1"));
    QVERIFY(desk.openFlight());
    desk.files.open(QUrl::fromLocalFile(desk.folder.filePath("shapes.geojson")));
    QCOMPARE(desk.notes.markers().size(), 1);
    QCOMPARE(desk.notes.markers()[0].name, "Tower");
}

void TestPlanFiles::problemsAreExplained()
{
    Desk desk;
    const QUrl target = QUrl::fromLocalFile(desk.folder.filePath("empty.geojson"));
    QCOMPARE(desk.files.save(target), QStringLiteral("There is nothing to save yet."));
    QVERIFY(!QFile::exists(target.toLocalFile()));
    QVERIFY(desk.files.open(target).startsWith("The file could not be opened"));
    QCOMPARE(desk.files.open(desk.write("photo.geojson", "\xff\xd8\xff")),
             QStringLiteral("This is not a GeoJSON or KML file."));
    desk.plan.setRoutePath(kPath);
    QVERIFY(desk.files.save(QUrl::fromLocalFile(desk.folder.filePath("no/such/folder.kml")))
                .startsWith("The file could not be saved"));
}

QTEST_GUILESS_MAIN(TestPlanFiles)
#include "tst_plan_files.moc"
