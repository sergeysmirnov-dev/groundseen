// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "live_flight.h"
#include "models/flight_alerts.h"

#include <QLocale>
#include <QSignalSpy>
#include <QTest>

namespace {

const QString kSurveyFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");

} // namespace

// The planted problems of tools/flight_sim.py: GPS is lost at 252 s, the link at 700 s.
class TestFlightAlerts : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale::English); }
    void warningStaysUntilItIsClosed();
    void closedWarningDoesNotReturn();
    void recordedFlightHasNoAlerts();
    void anotherFlightStartsClean();
};

void TestFlightAlerts::warningStaysUntilItIsClosed()
{
    FlightReplay replay;
    FlightAlerts alerts;
    alerts.setFlight(&replay);
    QSignalSpy raised(&alerts, &FlightAlerts::raised);
    LiveFlight flight(kSurveyFlight);
    replay.startLive();
    flight.sendUntil(replay, 240);
    QVERIFY(alerts.alerts().isEmpty()); // a change of the mode is not a warning

    flight.sendUntil(replay, 253.5);
    QCOMPARE(alerts.alerts().size(), 1);
    QCOMPARE(raised.count(), 1);
    QCOMPARE(alerts.alerts().first().title, QStringLiteral("GPS lost and not regained"));

    // The problem is over, the text follows it and the warning stays.
    flight.sendUntil(replay, 300);
    QCOMPARE(alerts.alerts().last().title, QStringLiteral("GPS lost for 6 s"));
    flight.sendUntil(replay, 720, 5);
    QCOMPARE(alerts.alerts().first().title, QStringLiteral("No link for 10 s"));
    replay.finishLive();
    QCOMPARE(alerts.alerts().last().title, QStringLiteral("GPS lost for 6 s"));
}

void TestFlightAlerts::closedWarningDoesNotReturn()
{
    FlightReplay replay;
    FlightAlerts alerts;
    alerts.setFlight(&replay);
    LiveFlight flight(kSurveyFlight);
    replay.startLive();
    flight.sendUntil(replay, 253.5);
    alerts.close(5); // no such warning
    QCOMPARE(alerts.alerts().size(), 1);
    alerts.close(0);
    QVERIFY(alerts.alerts().isEmpty());
    flight.sendUntil(replay, 253.9);
    flight.sendUntil(replay, 500, 5);
    for (const EventItem &alert : alerts.alerts())
        QVERIFY(!alert.title.startsWith("GPS"));
}

void TestFlightAlerts::recordedFlightHasNoAlerts()
{
    FlightReplay replay;
    FlightAlerts alerts;
    alerts.setFlight(&replay);
    replay.open(QUrl::fromLocalFile(kSurveyFlight));
    QTRY_VERIFY(replay.isLoaded());
    QVERIFY(replay.warningCount() > 0);
    QVERIFY(alerts.alerts().isEmpty());
}

void TestFlightAlerts::anotherFlightStartsClean()
{
    FlightReplay replay;
    FlightAlerts alerts;
    alerts.setFlight(&replay);
    LiveFlight flight(kSurveyFlight);
    replay.startLive();
    flight.sendUntil(replay, 260, 5);
    QVERIFY(!alerts.alerts().isEmpty());
    replay.finishLive();
    replay.startLive();
    QVERIFY(alerts.alerts().isEmpty());
}

QTEST_GUILESS_MAIN(TestFlightAlerts)
#include "tst_flight_alerts.moc"
