// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/tlog_reader.h"
#include "sources/udp_link.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace groundseen;

namespace {

QByteArray heartbeat(std::uint8_t systemId)
{
    mavlink_message_t message{};
    mavlink_msg_heartbeat_pack(systemId, 1, &message, MAV_TYPE_QUADROTOR, MAV_AUTOPILOT_ARDUPILOTMEGA, 0, 3,
                               MAV_STATE_ACTIVE);
    QByteArray bytes(MAVLINK_MAX_PACKET_LEN, 0);
    bytes.resize(mavlink_msg_to_send_buffer(reinterpret_cast<std::uint8_t *>(bytes.data()), &message));
    return bytes;
}

struct Listener {
    UdpLink link;
    quint16 port = 0;
    std::vector<ReceivedMessage> messages;
    qint64 nowUs = 0;
    QString recordingProblem;

    explicit Listener(const QString &logPath)
    {
        QObject::connect(&link, &UdpLink::opened, &link, [this](quint16 openedPort) { port = openedPort; });
        QObject::connect(&link, &UdpLink::recordingFailed, &link,
                         [this](const QString &reason) { recordingProblem = reason; });
        QObject::connect(&link, &UdpLink::received, &link,
                         [this](const std::vector<ReceivedMessage> &received, qint64 time) {
                             messages.insert(messages.end(), received.begin(), received.end());
                             nowUs = time;
                         });
        link.open(0, logPath, QHostAddress(QHostAddress::LocalHost));
    }

    void send(const QByteArray &data)
    {
        QUdpSocket sender;
        sender.writeDatagram(data, QHostAddress::LocalHost, port);
    }
};

} // namespace

class TestUdpLink : public QObject
{
    Q_OBJECT

private slots:
    void receivesAndRecords();
    void timeGoesOnInSilence();
    void busyPortIsReported();
    void olderLogIsKept();
};

void TestUdpLink::receivesAndRecords()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("новая папка/flight.tlog"));
    Listener listener(path);
    QVERIFY(listener.port != 0);
    listener.send(heartbeat(1) + heartbeat(2));
    listener.send(heartbeat(3));
    QTRY_COMPARE(listener.messages.size(), 3u);
    listener.link.close();
    QCOMPARE(listener.recordingProblem, QString());

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray log = file.readAll();
    std::vector<std::pair<std::int64_t, int>> recorded;
    const TlogStats stats = readTlog({reinterpret_cast<const std::uint8_t *>(log.constData()), std::size_t(log.size())},
                                     [&recorded](std::int64_t timestampUs, const mavlink_message_t &message) {
                                         if (message.sysid != 255)
                                             recorded.push_back({timestampUs, message.sysid});
                                     });
    QCOMPARE(stats.skippedByteCount, 0u);
    QCOMPARE(recorded.size(), 3u);
    for (std::size_t i = 0; i < recorded.size(); ++i) {
        QCOMPARE(recorded[i].first, listener.messages[i].timestampUs);
        QCOMPARE(recorded[i].second, int(listener.messages[i].message.sysid));
    }
}

void TestUdpLink::timeGoesOnInSilence()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("flight.tlog"));
    Listener listener(path);
    QTRY_VERIFY(listener.nowUs > 0);
    const qint64 earlierUs = listener.nowUs;
    QTRY_VERIFY(listener.nowUs > earlierUs + 1'100'000);
    QVERIFY(listener.messages.empty());
    // The own heartbeat of the station marks the time in the log.
    QVERIFY(QFileInfo(path).size() > 0);
    listener.link.close();
    // Nobody needs a log without a drone.
    QVERIFY(!QFileInfo::exists(path));
}

void TestUdpLink::busyPortIsReported()
{
    const QTemporaryDir folder;
    Listener first(folder.filePath(QStringLiteral("first.tlog")));
    UdpLink second;
    QSignalSpy failed(&second, &UdpLink::openFailed);
    second.open(first.port, folder.filePath(QStringLiteral("second.tlog")),
                QHostAddress(QHostAddress::LocalHost));
    QCOMPARE(failed.count(), 1);
    QVERIFY(!QFileInfo::exists(folder.filePath(QStringLiteral("second.tlog"))));
}

void TestUdpLink::olderLogIsKept()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("flight.tlog"));
    QFile older(path);
    QVERIFY(older.open(QIODevice::WriteOnly));
    older.write("older flight");
    older.close();

    Listener listener(path);
    QVERIFY(!listener.recordingProblem.isEmpty());
    listener.send(heartbeat(1));
    QTRY_COMPARE(listener.messages.size(), 1u); // still shows the flight
    listener.link.close();
    QCOMPARE(QFileInfo(path).size(), 12);
}

QTEST_GUILESS_MAIN(TestUdpLink)
#include "tst_udp_link.moc"
