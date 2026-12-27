// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/coverage_check.h"
#include "models/flight_notes.h"
#include "models/flight_replay.h"
#include "models/flight_report.h"
#include "models/report_writer.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

// Number of pages, or -1 when the file is not a PDF.
int pageCount(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return -1;
    const QByteArray content = file.readAll();
    if (!content.startsWith("%PDF-") || !content.trimmed().endsWith("%%EOF"))
        return -1;
    return int(content.count("/Type /Page\n"));
}

} // namespace

class TestFlightReport : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void surveyFlightIsSaved();
    void emptyReportIsSaved();
    void manyEventsTakeMorePages();
    void oneEventLongerThanAPageDoesNotHang();
    void failureIsReported();
};

void TestFlightReport::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Two builds may run the same test at once and must not share a folder.
    QCoreApplication::setApplicationName(
        QStringLiteral("TestFlightReport-") + QDir(QCoreApplication::applicationDirPath()).dirName());
}

void TestFlightReport::cleanupTestCase()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

void TestFlightReport::surveyFlightIsSaved()
{
    QTemporaryDir folder;
    const QUrl file = QUrl::fromLocalFile(folder.filePath("report.pdf"));
    FlightReplay replay;
    FlightNotes notes;
    notes.setFlight(&replay);
    CoverageCheck coverage;
    coverage.setNotes(&notes);
    ReportWriter writer;
    QVERIFY(!writer.save(file).isEmpty());
    writer.setProperty("coverage", QVariant::fromValue(&coverage));
    QVERIFY(!writer.save(file).isEmpty()); // no flight yet

    replay.open(QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")));
    QVERIFY(QTest::qWaitFor([&replay] { return !replay.isLoading(); }));
    QCOMPARE(writer.suggestedName(), "flight_2026-05-12_1030.pdf");
    QCOMPARE(writer.save(file), QString());
    const int plainPages = pageCount(file.toLocalFile());
    QVERIFY(plainPages >= 1);

    // A site and a marker add their own parts.
    const QGeoCoordinate corner(-35.3633, 149.1652);
    notes.setSite({corner, corner.atDistanceAndAzimuth(100, 90), corner.atDistanceAndAzimuth(100, 0)});
    notes.addMarker(corner, 60, "Roof", "Look again");
    QVERIFY(!writer.save(file).isEmpty()); // the numbers are not ready
    QVERIFY(QTest::qWaitFor([&coverage] { return !coverage.isBusy(); }, 20'000));
    QCOMPARE(writer.save(file), QString());
    QVERIFY(pageCount(file.toLocalFile()) > plainPages);

    QVERIFY(!writer.save(QUrl::fromLocalFile(folder.filePath("missing/report.pdf"))).isEmpty());
}

void TestFlightReport::emptyReportIsSaved()
{
    QTemporaryDir folder;
    const QString path = folder.filePath("report.pdf");
    QCOMPARE(writePdf({}, path), "");
    QCOMPARE(pageCount(path), 1);
}

void TestFlightReport::manyEventsTakeMorePages()
{
    QTemporaryDir folder;
    const QString path = folder.filePath("report.pdf");
    FlightReport report;
    for (int i = 0; i < 200; ++i)
        report.events.append({.timeS = double(i), .warning = true, .title = "GPS lost", .detail = "Detail"});
    QCOMPARE(writePdf(report, path), "");
    QVERIFY(pageCount(path) >= 5);
}

void TestFlightReport::oneEventLongerThanAPageDoesNotHang()
{
    QTemporaryDir folder;
    const QString path = folder.filePath("report.pdf");
    FlightReport report;
    report.events.append({.title = QString("word ").repeated(5'000)});
    QCOMPARE(writePdf(report, path), "");
    QVERIFY(pageCount(path) >= 1);
}

void TestFlightReport::failureIsReported()
{
    QTemporaryDir folder;
    QVERIFY(!writePdf({}, folder.filePath("missing/report.pdf")).isEmpty());
}

QTEST_MAIN(TestFlightReport)
#include "tst_flight_report.moc"
