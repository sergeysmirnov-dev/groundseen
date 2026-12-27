// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/udp_link.h"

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
// Usual numbers of a ground station.
constexpr std::uint8_t kStationSystemId = 255;
constexpr std::uint8_t kStationComponentId = MAV_COMP_ID_MISSIONPLANNER;

} // namespace

UdpLink::UdpLink(QObject *parent)
    : QObject(parent), m_socket(this), m_log(this), m_deliveryTimer(this), m_heartbeatTimer(this)
{
    m_deliveryTimer.setInterval(kDeliveryIntervalMs);
    m_heartbeatTimer.setInterval(kHeartbeatIntervalMs);
    connect(&m_socket, &QUdpSocket::readyRead, this, &UdpLink::readDatagrams);
    connect(&m_deliveryTimer, &QTimer::timeout, this, &UdpLink::deliver);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, &UdpLink::recordOwnHeartbeat);
}

void UdpLink::open(std::uint16_t port, const QString &logPath)
{
    close();
    if (!m_socket.bind(QHostAddress::AnyIPv4, port)) {
        emit openFailed(m_socket.errorString());
        return;
    }
    m_startUs = QDateTime::currentMSecsSinceEpoch() * 1000;
    m_sinceStart.start();
    m_stream = {};
    m_logStart.clear();
    m_startReported = false;
    m_heardAnyone = false;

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
    recordOwnHeartbeat();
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
        const QByteArray data = m_socket.receiveDatagram().data();
        const std::int64_t timestampUs = nowUs();
        m_stream.feed({reinterpret_cast<const std::uint8_t *>(data.constData()), std::size_t(data.size())},
                      [this, timestampUs](const mavlink_message_t &message, std::span<const std::uint8_t> packet) {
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

// Shows in the log that the station was still listening when the vehicle was silent.
void UdpLink::recordOwnHeartbeat()
{
    mavlink_message_t message{};
    mavlink_msg_heartbeat_pack(kStationSystemId, kStationComponentId, &message, MAV_TYPE_GCS, MAV_AUTOPILOT_INVALID,
                               0, 0, MAV_STATE_ACTIVE);
    std::array<std::uint8_t, MAVLINK_MAX_PACKET_LEN> bytes;
    const std::size_t size = mavlink_msg_to_send_buffer(bytes.data(), &message);
    recordPacket(nowUs(), std::span(bytes).first(size));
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
