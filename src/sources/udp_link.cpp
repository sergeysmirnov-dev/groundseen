// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/udp_link.h"

#include "mavlink/station.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QNetworkDatagram>
#include <QtEndian>

#include <array>

namespace groundseen {

namespace {

constexpr int kDeliveryIntervalMs = 100;
constexpr int kHeartbeatIntervalMs = 1'000;
constexpr qsizetype kReportedStartBytes = 4096;

} // namespace

UdpLink::UdpLink(QObject *parent)
    : QObject(parent), m_socket(this), m_log(this), m_deliveryTimer(this), m_heartbeatTimer(this)
{
    m_deliveryTimer.setInterval(kDeliveryIntervalMs);
    m_heartbeatTimer.setInterval(kHeartbeatIntervalMs);
    connect(&m_socket, &QUdpSocket::readyRead, this, &UdpLink::readDatagrams);
    connect(&m_deliveryTimer, &QTimer::timeout, this, &UdpLink::deliver);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, &UdpLink::handleOwnHeartbeat);
}

void UdpLink::open(std::uint16_t port, const QString &logPath, const QHostAddress &address)
{
    close();
    if (!m_socket.bind(address, port)) {
        emit openFailed(m_socket.errorString());
        return;
    }
    m_startUs = QDateTime::currentMSecsSinceEpoch() * 1000;
    m_sinceStart.start();
    m_stream = {};
    m_logStart.clear();
    m_startReported = false;
    m_heardAnyone = false;
    m_vehicleAddresses.clear();
    m_targetSystemId = 0;

    m_log.setFileName(logPath);
    QDir().mkpath(QFileInfo(logPath).path());
    // Never writes over an older flight.
    const bool recording = m_log.open(QIODevice::WriteOnly | QIODevice::NewOnly);
    emit opened(m_socket.localPort());
    if (!recording)
        emit recordingFailed(m_log.errorString());
    m_deliveryTimer.start();
    m_heartbeatTimer.start();
}

void UdpLink::close()
{
    if (m_socket.state() == QAbstractSocket::UnconnectedState)
        return;
    readDatagrams();
    m_targetSystemId = 0; // the last heartbeat only marks the end of the recording
    handleOwnHeartbeat();
    deliver();
    m_deliveryTimer.stop();
    m_heartbeatTimer.stop();
    m_socket.close();
    finishRecording();
    emit closed();
}

void UdpLink::finishRecording()
{
    if (!m_log.isOpen())
        return;
    if (!m_startReported)
        emit recordingStarted(m_logStart);
    m_log.close();
    if (!m_heardAnyone)
        m_log.remove();
}

void UdpLink::readDatagrams()
{
    while (m_socket.hasPendingDatagrams()) {
        const QNetworkDatagram datagram = m_socket.receiveDatagram();
        const QByteArray data = datagram.data();
        const std::int64_t timestampUs = nowUs();
        m_stream.feed({reinterpret_cast<const std::uint8_t *>(data.constData()), std::size_t(data.size())},
                      [&](const mavlink_message_t &message, std::span<const std::uint8_t> packet) {
                          if (message.compid == MAV_COMP_ID_AUTOPILOT1) {
                              m_vehicleAddresses[message.sysid] = {datagram.senderAddress(),
                                                                   quint16(datagram.senderPort())};
                          }
                          m_heardAnyone = true;
                          recordPacket(timestampUs, packet);
                          m_messages.push_back({timestampUs, message});
                      });
    }
}

void UdpLink::deliver()
{
    emit received(m_messages, nowUs());
    m_messages.clear();
}

void UdpLink::recordPacket(std::int64_t timestampUs, std::span<const std::uint8_t> packet)
{
    if (!m_log.isOpen())
        return;
    const quint64 bigEndianUs = qToBigEndian(quint64(timestampUs));
    const auto size = qint64(packet.size());
    if (m_log.write(reinterpret_cast<const char *>(&bigEndianUs), sizeof(bigEndianUs)) != sizeof(bigEndianUs)
        || m_log.write(reinterpret_cast<const char *>(packet.data()), size) != size) {
        emit recordingFailed(m_log.errorString());
        m_log.close();
        return;
    }
    if (m_startReported)
        return;
    m_logStart.append(reinterpret_cast<const char *>(&bigEndianUs), sizeof(bigEndianUs));
    m_logStart.append(reinterpret_cast<const char *>(packet.data()), size);
    if (m_logStart.size() >= kReportedStartBytes) {
        m_startReported = true;
        emit recordingStarted(m_logStart);
    }
}

void UdpLink::setTarget(std::uint8_t systemId)
{
    m_targetSystemId = systemId;
    if (systemId != 0)
        handleOwnHeartbeat();
}

void UdpLink::sendCommand(const Command &command, int attempt)
{
    if (m_targetSystemId != 0)
        transmit(packCommand(command, m_targetSystemId, attempt, kStationSystemId, kStationComponentId));
}

void UdpLink::sendSpeeds(const Speeds &speeds)
{
    if (m_targetSystemId != 0)
        transmit(packSpeeds(speeds, m_targetSystemId, kStationSystemId, kStationComponentId));
}

void UdpLink::sendPlanMessage(const PlanMessage &message)
{
    if (m_targetSystemId != 0)
        transmit(packPlanMessage(message, m_targetSystemId));
}

// Sent packets are recorded too: later they show what the operator did.
void UdpLink::transmit(const mavlink_message_t &message)
{
    std::array<std::uint8_t, MAVLINK_MAX_PACKET_LEN> bytes;
    const auto packet = std::span(bytes).first(mavlink_msg_to_send_buffer(bytes.data(), &message));
    recordPacket(nowUs(), packet);
    const auto address = m_vehicleAddresses.find(m_targetSystemId);
    if (address != m_vehicleAddresses.end()) {
        m_socket.writeDatagram(reinterpret_cast<const char *>(packet.data()), qint64(packet.size()),
                               address->second.host, address->second.port);
    }
}

// Recorded even while nothing is sent. This shows in the log that the station was still
// listening when the vehicle was silent.
void UdpLink::handleOwnHeartbeat()
{
    mavlink_message_t message{};
    mavlink_msg_heartbeat_pack(kStationSystemId, kStationComponentId, &message, MAV_TYPE_GCS, MAV_AUTOPILOT_INVALID,
                               0, 0, MAV_STATE_ACTIVE);
    transmit(message);
    // At most a second is lost if the computer switches off.
    if (m_log.isOpen() && !m_log.flush()) {
        emit recordingFailed(m_log.errorString());
        m_log.close();
    }
}

std::int64_t UdpLink::nowUs() const
{
    return m_startUs + m_sinceStart.nsecsElapsed() / 1000;
}

} // namespace groundseen
