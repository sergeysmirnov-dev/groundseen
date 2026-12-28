// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <mavlink/ardupilotmega/mavlink.h>

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace groundseen {

// What this station sends while it exchanges a plan.
using PlanMessage = std::variant<mavlink_mission_count_t, mavlink_mission_item_int_t,
                                 mavlink_mission_request_list_t, mavlink_mission_request_int_t,
                                 mavlink_mission_ack_t>;

[[nodiscard]] mavlink_message_t packPlanMessage(PlanMessage message, std::uint8_t targetSystemId);

enum class PlanState {
    Idle,
    Running,
    Done,
    Rejected,
    NoAnswer,
};

// Sends a list of mission or fence items to an autopilot, or reads one from it. The receiver
// of a list asks for its items one by one, so a lost packet is simply asked for again.
class PlanTransfer
{
public:
    void startSending(MAV_MISSION_TYPE type, std::vector<mavlink_mission_item_int_t> items);
    void startReading(MAV_MISSION_TYPE type);
    void cancel();

    // What has to be sent now, if anything. Call it regularly and after every message.
    [[nodiscard]] std::optional<PlanMessage> takeDue(std::int64_t nowUs);
    // Messages of other kinds and for other stations are ignored.
    void onMessage(const mavlink_message_t &message);

    [[nodiscard]] PlanState state() const { return m_state; }
    // Why the list was rejected, a MAV_MISSION_RESULT.
    [[nodiscard]] int result() const { return m_result; }
    [[nodiscard]] MAV_MISSION_TYPE type() const { return m_type; }
    [[nodiscard]] int doneCount() const { return m_doneCount; }
    [[nodiscard]] int totalCount() const { return m_totalCount; }
    // Complete when reading is done.
    [[nodiscard]] const std::vector<mavlink_mission_item_int_t> &items() const { return m_items; }

private:
    void begin(MAV_MISSION_TYPE type, bool sending);
    void say(PlanMessage message);
    void requestNext();

    MAV_MISSION_TYPE m_type = MAV_MISSION_TYPE_MISSION;
    bool m_sending = false;
    std::vector<mavlink_mission_item_int_t> m_items;
    int m_doneCount = 0;
    int m_totalCount = 0;
    PlanState m_state = PlanState::Idle;
    int m_result = MAV_MISSION_ACCEPTED;
    std::optional<PlanMessage> m_last; // repeated until something is heard
    int m_attempt = 0;
    std::optional<std::int64_t> m_deadlineUs; // empty before the first attempt
};

} // namespace groundseen
