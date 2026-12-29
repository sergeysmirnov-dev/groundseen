// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sources/tlog_reader.h"
#include "sources/udp_link.h"

#include <QFile>
#include <QtEndian>

#include <cstdint>
#include <vector>

// Writes a log with the messages of another one after they were changed.
template <typename Change>
bool copyLog(const QString &from, const QString &to, Change change)
{
    QFile original(from);
    QFile copy(to);
    if (!original.open(QIODevice::ReadOnly) || !copy.open(QIODevice::WriteOnly))
        return false;
    const QByteArray log = original.readAll();
    std::vector<groundseen::ReceivedMessage> messages;
    (void)groundseen::readTlog({reinterpret_cast<const std::uint8_t *>(log.constData()), std::size_t(log.size())},
                               [&messages](std::int64_t timestampUs, const mavlink_message_t &message) {
                                   messages.push_back({timestampUs, message});
                               });
    change(messages);
    for (const groundseen::ReceivedMessage &received : messages) {
        std::uint8_t record[8 + MAVLINK_MAX_PACKET_LEN];
        qToBigEndian(received.timestampUs, record);
        const int size = 8 + mavlink_msg_to_send_buffer(record + 8, &received.message);
        if (copy.write(reinterpret_cast<const char *>(record), size) != size)
            return false;
    }
    return true;
}

// Takes a photo below the drone every few seconds.
inline void addPhotos(std::vector<groundseen::ReceivedMessage> &messages, double stepS)
{
    std::vector<groundseen::ReceivedMessage> withPhotos;
    std::int64_t nextUs = 0;
    std::uint16_t number = 0;
    for (const groundseen::ReceivedMessage &received : messages) {
        withPhotos.push_back(received);
        const mavlink_message_t &message = received.message;
        if (message.msgid != MAVLINK_MSG_ID_GLOBAL_POSITION_INT || received.timestampUs < nextUs)
            continue;
        nextUs = received.timestampUs + std::int64_t(stepS * 1e6);
        mavlink_message_t photo{};
        mavlink_msg_camera_feedback_pack(message.sysid, message.compid, &photo, std::uint64_t(received.timestampUs), 0,
                                         0, ++number, mavlink_msg_global_position_int_get_lat(&message),
                                         mavlink_msg_global_position_int_get_lon(&message), 0,
                                         float(mavlink_msg_global_position_int_get_relative_alt(&message)) / 1000, 0, 0,
                                         0, 0, CAMERA_FEEDBACK_PHOTO, number);
        withPhotos.push_back({received.timestampUs, photo});
    }
    messages = std::move(withPhotos);
}
