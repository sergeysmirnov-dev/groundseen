// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mavlink/commands.h"
#include "mavlink/plan_transfer.h"
#include "sources/packet_reader.h"

#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

#include <cstdint>
#include <map>
#include <vector>

namespace groundseen {

struct ReceivedMessage {
    std::int64_t timestampUs = 0;
    mavlink_message_t message{};
};

// Listens to telemetry on a UDP port and saves every packet to a .tlog file. Sends nothing
// until a vehicle is chosen with setTarget.
// When nobody was heard, no file is left behind.
// Made for a worker thread: writing to a slow disk must not stop the screen.
class UdpLink : public QObject
{
    Q_OBJECT

public:
    explicit UdpLink(QObject *parent = nullptr);

    // Port 0 lets the system choose a free one. With the address of this computer only programs
    // on it are heard, and a firewall has nothing to ask about.
    void open(std::uint16_t port, const QString &logPath,
              const QHostAddress &address = QHostAddress(QHostAddress::AnyIPv4));
    void close();

    // From now on the vehicle hears this station once a second and accepts commands from it.
    // They go to the address its packets come from. Zero means listening only.
    void setTarget(std::uint8_t systemId);
    void sendCommand(const groundseen::Command &command, int attempt);
    void sendSpeeds(const groundseen::Speeds &speeds);
    void sendPlanMessage(const groundseen::PlanMessage &message);

signals:
    void opened(quint16 port);
    void openFailed(const QString &reason);
    void closed();
    // The beginning of the file, enough to tell this recording from others.
    void recordingStarted(const QByteArray &firstBytes);
    // The flight goes on without a recording.
    void recordingFailed(const QString &reason);
    // Several times a second, also when nothing arrived: then only the time moves on.
    void received(const std::vector<groundseen::ReceivedMessage> &messages, qint64 nowUs);

private:
    void readDatagrams();
    void deliver();
    void recordPacket(std::int64_t timestampUs, std::span<const std::uint8_t> packet);
    void handleOwnHeartbeat();
    void transmit(const mavlink_message_t &message);
    void finishRecording();
    std::int64_t nowUs() const;

    QUdpSocket m_socket;
    QFile m_log;
    QByteArray m_logStart;
    bool m_startReported = false;
    bool m_heardAnyone = false;
    PacketStream m_stream;
    std::vector<ReceivedMessage> m_messages;
    struct Address {
        QHostAddress host;
        quint16 port = 0;
    };
    std::map<std::uint8_t, Address> m_vehicleAddresses; // by system id
    std::uint8_t m_targetSystemId = 0; // 0 while only listening
    QTimer m_deliveryTimer;
    QTimer m_heartbeatTimer;
    // A computer may set its clock during a flight, so it is read only once.
    std::int64_t m_startUs = 0;
    QElapsedTimer m_sinceStart;
};

} // namespace groundseen
