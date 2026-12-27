// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_replay.h"
#include "sources/tlog_reader.h"

#include <QFile>

#include <algorithm>
#include <functional>

// Gives a recorded flight to the replay in small parts, as if it were in the air now.
class LiveFlight
{
public:
    explicit LiveFlight(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return;
        const QByteArray log = file.readAll();
        (void)groundseen::readTlog(
            {reinterpret_cast<const std::uint8_t *>(log.constData()), std::size_t(log.size())},
            [this](std::int64_t timestampUs, const mavlink_message_t &message) {
                m_messages.push_back({timestampUs, message});
            });
        // The flight begins with the first packet of the drone, the station may be earlier.
        const auto first = std::ranges::find(m_messages, std::uint8_t(MAV_COMP_ID_AUTOPILOT1),
                                             [](const auto &received) { return received.message.compid; });
        if (first != m_messages.end())
            m_startUs = m_nowUs = first->timestampUs;
    }

    // Calls afterStep every half a second of the flight.
    void sendUntil(FlightReplay &replay, double timeS, const std::function<void()> &afterStep = {})
    {
        constexpr std::int64_t stepUs = 500'000;
        const std::int64_t endUs = m_startUs + std::int64_t(timeS * 1e6);
        while (m_nowUs < endUs) {
            m_nowUs = std::min(m_nowUs + stepUs, endUs);
            std::vector<groundseen::ReceivedMessage> part;
            for (; m_next < m_messages.size() && m_messages[m_next].timestampUs <= m_nowUs; ++m_next)
                part.push_back(m_messages[m_next]);
            replay.addLive(part, m_nowUs);
            if (afterStep)
                afterStep();
        }
    }

private:
    std::vector<groundseen::ReceivedMessage> m_messages;
    std::size_t m_next = 0;
    std::int64_t m_startUs = 0;
    std::int64_t m_nowUs = 0;
};
