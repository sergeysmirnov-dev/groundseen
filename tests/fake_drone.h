// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/drone_commands.h"
#include "plan_storage.h"

#include <QNetworkDatagram>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUdpSocket>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <optional>

namespace groundseen {

inline quint16 freePort()
{
    QUdpSocket socket;
    socket.bind(QHostAddress::LocalHost, 0);
    return socket.localPort();
}

// Answers commands like an autopilot, without flying anywhere.
class FakeDrone : public QObject
{
public:
    quint16 stationPort = 0;
    std::uint8_t type = MAV_TYPE_QUADROTOR;
    bool armed = false;
    double heightM = 0;
    std::optional<int> answer = MAV_RESULT_ACCEPTED; // empty for silence
    QList<int> commands;
    QList<double> modes;
    int stationHeartbeats = 0;
    bool sendsPosition = true;
    bool isAsked = true; // for the position
    std::uint32_t uptimeMs = 100'000;
    QByteArray complaint; // sent with every refusal
    bool hasGimbal = false;
    double cameraPitchDeg = 0;
    double viewAngleDeg = 0; // 0 is not sent
    bool reportsZoom = true;
    double zoomDirection = 0;
    mavlink_command_int_t lastPlace{};
    double takeOffHeightM = 0;
    int highestConfirmation = 0;
    std::uint32_t mode = COPTER_MODE_GUIDED;
    bool obeysModes = false;
    bool fenceActive = false;
    QList<Speeds> speeds;
    PlanStorage route{MAV_MISSION_TYPE_MISSION};
    PlanStorage fence{MAV_MISSION_TYPE_FENCE};

    void restart()
    {
        armed = false;
        heightM = 0;
        uptimeMs = 0;
        isAsked = false;
    }

    FakeDrone()
    {
        m_socket.bind(QHostAddress::LocalHost, 0);
        connect(&m_socket, &QUdpSocket::readyRead, this, &FakeDrone::read);
        connect(&m_timer, &QTimer::timeout, this, &FakeDrone::report);
        m_timer.start(100);
    }

private:
    void send(const mavlink_message_t &message)
    {
        QByteArray bytes(MAVLINK_MAX_PACKET_LEN, 0);
        bytes.resize(mavlink_msg_to_send_buffer(reinterpret_cast<std::uint8_t *>(bytes.data()), &message));
        m_socket.writeDatagram(bytes, QHostAddress::LocalHost, stationPort);
    }

    void report()
    {
        mavlink_message_t message{};
        mavlink_msg_heartbeat_pack(7, MAV_COMP_ID_AUTOPILOT1, &message, type, MAV_AUTOPILOT_ARDUPILOTMEGA,
                                   armed ? MAV_MODE_FLAG_SAFETY_ARMED : 0, mode, MAV_STATE_ACTIVE);
        send(message);
        if (hasGimbal) {
            const float levelAndRight[] = {std::sqrt(0.5F), 0, 0, std::sqrt(0.5F)};
            mavlink_msg_gimbal_device_attitude_status_pack(
                7, MAV_COMP_ID_AUTOPILOT1, &message, 0, 0, 0, GIMBAL_DEVICE_FLAGS_YAW_IN_VEHICLE_FRAME,
                levelAndRight, 0, 0, 0, 0, 0, 0, 1);
            send(message);
        }
        if (viewAngleDeg > 0) {
            const float noTurn[] = {1, 0, 0, 0};
            mavlink_msg_camera_fov_status_pack(7, MAV_COMP_ID_AUTOPILOT1, &message, 0, 0, 0, 0, 0, 0, 0, noTurn,
                                               float(viewAngleDeg), 35, 0, 0);
            send(message);
        }
        uptimeMs += 100;
        if (!sendsPosition || !isAsked)
            return;
        mavlink_msg_global_position_int_pack(7, MAV_COMP_ID_AUTOPILOT1, &message, uptimeMs, -353633000, 1491652000, 584000,
                                             std::int32_t(heightM * 1000), 0, 0, 0, 0);
        send(message);
    }

    void read()
    {
        while (m_socket.hasPendingDatagrams()) {
            const QByteArray data = m_socket.receiveDatagram().data();
            m_stream.feed({reinterpret_cast<const std::uint8_t *>(data.constData()), std::size_t(data.size())},
                          [this](const mavlink_message_t &message, auto) { handle(message); });
        }
    }

    void handle(const mavlink_message_t &message)
    {
        int command = 0;
        if (message.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
            ++stationHeartbeats;
            return;
        }
        if (message.msgid == MAVLINK_MSG_ID_SET_POSITION_TARGET_LOCAL_NED) {
            mavlink_set_position_target_local_ned_t data;
            mavlink_msg_set_position_target_local_ned_decode(&message, &data);
            speeds.append({data.vx, data.vy, -data.vz, qRadiansToDegrees(double(data.yaw_rate))});
            return;
        }
        for (PlanStorage *storage : {&route, &fence}) {
            for (const mavlink_message_t &reply : storage->answer(message))
                send(reply);
        }
        if (message.msgid != MAVLINK_MSG_ID_COMMAND_LONG && message.msgid != MAVLINK_MSG_ID_COMMAND_INT)
            return;
        if (message.msgid == MAVLINK_MSG_ID_COMMAND_LONG) {
            mavlink_command_long_t data;
            mavlink_msg_command_long_decode(&message, &data);
            command = data.command;
            highestConfirmation = std::max(highestConfirmation, int(data.confirmation));
            if (command == MAV_CMD_DO_SET_MODE)
                modes.append(double(data.param2));
            if (command == MAV_CMD_DO_SET_MODE && obeysModes)
                mode = std::uint32_t(data.param2);
            if (command == MAV_CMD_SET_MESSAGE_INTERVAL && data.param1 == float(MAVLINK_MSG_ID_GLOBAL_POSITION_INT))
                isAsked = true;
            if (command == MAV_CMD_NAV_TAKEOFF)
                takeOffHeightM = double(data.param7);
            if (command == MAV_CMD_DO_FENCE_ENABLE)
                fenceActive = data.param1 == 1.0F;
            if (command == MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW)
                cameraPitchDeg = double(data.param1);
            if (command == MAV_CMD_SET_CAMERA_ZOOM) {
                zoomDirection = double(data.param2);
                if (reportsZoom && zoomDirection != 0)
                    viewAngleDeg = zoomDirection > 0 ? 20 : 60;
            }
        } else if (message.msgid == MAVLINK_MSG_ID_COMMAND_INT) {
            mavlink_msg_command_int_decode(&message, &lastPlace);
            command = lastPlace.command;
        }
        commands.append(command);
        if (!answer)
            return;
        mavlink_message_t reply{};
        mavlink_msg_command_ack_pack(7, MAV_COMP_ID_AUTOPILOT1, &reply, std::uint16_t(command),
                                     std::uint8_t(*answer), 0, 0, 255, 0);
        send(reply);
        if (*answer != MAV_RESULT_ACCEPTED && !complaint.isEmpty()) {
            mavlink_msg_statustext_pack(7, MAV_COMP_ID_AUTOPILOT1, &reply, MAV_SEVERITY_CRITICAL,
                                        complaint.leftJustified(50, '\0').constData(), 0, 0);
            send(reply);
        }
    }

    QUdpSocket m_socket;
    QTimer m_timer;
    PacketStream m_stream;
};

struct Station {
    QTemporaryDir folder;
    FlightReplay flight;
    LiveLink link;
    DroneCommands commands;
    FakeDrone drone;

    Station()
    {
        link.setFlight(&flight);
        link.setPort(freePort());
        link.setProperty("logFolder", folder.path());
        link.setProperty("localOnly", true);
        commands.setLink(&link);
        drone.stationPort = quint16(link.port());
        link.start();
    }

    bool hearDrone()
    {
        return QTest::qWaitFor([this] { return commands.isSupported(); });
    }

    bool enable()
    {
        if (!hearDrone())
            return false;
        commands.enable();
        return QTest::qWaitFor([this] { return commands.canTakeOff() || commands.canFly(); });
    }
};

} // namespace groundseen
