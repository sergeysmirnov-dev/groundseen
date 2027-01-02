// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/live_link.h"

#include <QDir>
#include <QLocale>
#include <QTemporaryDir>
#include <QTest>
#include <QUdpSocket>

#include <cmath>

namespace {

const QString kSurveyFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");

quint16 freePort()
{
    QUdpSocket socket;
    socket.bind(QHostAddress::LocalHost, 0);
    return socket.localPort();
}

struct Station {
    QTemporaryDir folder;
    FlightReplay flight;
    LiveLink link;
    QUdpSocket drone;

    Station()
    {
        link.setProperty("flight", QVariant::fromValue(&flight));
        link.setPort(freePort());
        link.setProperty("logFolder", folder.path());
        link.setProperty("localOnly", true);
    }

    bool connectToDrone()
    {
        link.start();
        return QTest::qWaitFor([this] { return link.isActive(); });
    }

    QStringList logs() const { return QDir(folder.path()).entryList(QDir::Files); }

    // Sends the beginning of the recorded flight at once.
    void sendPackets(int count)
    {
        QFile file(kSurveyFlight);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray log = file.read(200'000);
        qsizetype at = 0;
        for (int i = 0; i < count; ++i) {
            const qsizetype size = 12 + quint8(log[at + 9]);
            drone.writeDatagram(log.mid(at + 8, size), QHostAddress::LocalHost, quint16(link.port()));
            at += 8 + size;
        }
    }
};

} // namespace

class TestLiveLink : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale::English); }
    void showsAndRecordsTheFlight();
    void aBusyScreenShowsNoOldStates();
    void connectingAgainStartsAnotherFlight();
    void busyPortIsExplained();
    void silenceLeavesNoRecording();
};

void TestLiveLink::showsAndRecordsTheFlight()
{
    Station station;
    QVERIFY(station.connectToDrone());
    QVERIFY(station.flight.isLive());
    QVERIFY(!station.flight.isLoaded());
    station.sendPackets(200);
    QTRY_VERIFY(station.flight.isLoaded());
    QTRY_COMPARE(station.flight.mode(), QStringLiteral("GUIDED"));
    QTRY_VERIFY(!station.flight.flightId().isEmpty());
    station.link.stop();
    QTRY_VERIFY(!station.link.isActive());
    QVERIFY(!station.flight.isLive());
    QVERIFY(station.flight.isLoaded());

    QCOMPARE(station.logs().size(), 1);
    // The recording is the same flight, so the notes of the user will be found.
    FlightReplay recorded;
    recorded.open(QUrl::fromLocalFile(station.folder.filePath(station.logs().first())));
    QTRY_VERIFY(!recorded.isLoading());
    QCOMPARE(recorded.errorText(), QString());
    QCOMPARE(recorded.flightId(), station.flight.flightId());
    QVERIFY(std::abs(recorded.durationS() - station.flight.durationS()) < 0.05);
    QCOMPARE(recorded.messages(), station.flight.messages());
}

void TestLiveLink::aBusyScreenShowsNoOldStates()
{
    Station station;
    QVERIFY(station.connectToDrone());
    std::vector<std::size_t> counts;
    connect(&station.link, &LiveLink::received, this,
            [&counts](const std::vector<groundseen::ReceivedMessage> &messages) { counts.push_back(messages.size()); });
    station.sendPackets(100);
    QThread::msleep(1000); // ten deliveries
    QCoreApplication::processEvents();
    QCOMPARE(counts.size(), 1u);
    QVERIFY(counts.front() >= 100);
}

void TestLiveLink::connectingAgainStartsAnotherFlight()
{
    Station station;
    QVERIFY(station.connectToDrone());
    station.link.stop();
    QTRY_VERIFY(!station.link.isActive());
    QVERIFY(station.connectToDrone());
    QVERIFY(station.flight.isLive());
    QVERIFY(!station.flight.isLoaded());
}

void TestLiveLink::busyPortIsExplained()
{
    Station station;
    QUdpSocket other;
    QVERIFY(other.bind(QHostAddress::LocalHost, 0));
    station.link.setPort(other.localPort());
    station.link.start();
    QTRY_VERIFY(!station.link.problem().isEmpty());
    QVERIFY(!station.link.isActive());
    QVERIFY(!station.flight.isLive());

    other.close();
    QVERIFY(station.connectToDrone());
    QCOMPARE(station.link.problem(), QString());
}

void TestLiveLink::silenceLeavesNoRecording()
{
    Station station;
    QVERIFY(station.connectToDrone());
    QTRY_COMPARE(station.logs().size(), 1);
    station.link.stop();
    QTRY_VERIFY(!station.link.isActive());
    QVERIFY(station.logs().isEmpty());
}

QTEST_GUILESS_MAIN(TestLiveLink)
#include "tst_live_link.moc"
