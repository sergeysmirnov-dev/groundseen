// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/plan_transfer.h"

#include "mavlink/station.h"

#include <algorithm>
#include <utility>

namespace groundseen {

namespace {

// Recommended by the description of the protocol.
constexpr std::int64_t kAnswerTimeoutUs = 1'500'000;
constexpr int kMaxAttempts = 6;

bool isForUs(std::uint8_t targetSystemId)
{
    return targetSystemId == kStationSystemId || targetSystemId == 0;
}

mavlink_message_t pack(const mavlink_mission_count_t &data)
{
    mavlink_message_t message{};
    mavlink_msg_mission_count_encode(kStationSystemId, kStationComponentId, &message, &data);
    return message;
}

mavlink_message_t pack(const mavlink_mission_item_int_t &data)
{
    mavlink_message_t message{};
    mavlink_msg_mission_item_int_encode(kStationSystemId, kStationComponentId, &message, &data);
    return message;
}

mavlink_message_t pack(const mavlink_mission_request_list_t &data)
{
    mavlink_message_t message{};
    mavlink_msg_mission_request_list_encode(kStationSystemId, kStationComponentId, &message, &data);
    return message;
}

mavlink_message_t pack(const mavlink_mission_request_int_t &data)
{
    mavlink_message_t message{};
    mavlink_msg_mission_request_int_encode(kStationSystemId, kStationComponentId, &message, &data);
    return message;
}

mavlink_message_t pack(const mavlink_mission_ack_t &data)
{
    mavlink_message_t message{};
    mavlink_msg_mission_ack_encode(kStationSystemId, kStationComponentId, &message, &data);
    return message;
}

} // namespace

mavlink_message_t packPlanMessage(PlanMessage message, std::uint8_t targetSystemId)
{
    return std::visit(
        [targetSystemId](auto &data) {
            data.target_system = targetSystemId;
            data.target_component = MAV_COMP_ID_AUTOPILOT1;
            return pack(data);
        },
        message);
}

void PlanTransfer::begin(MAV_MISSION_TYPE type, bool sending)
{
    *this = {};
    m_type = type;
    m_sending = sending;
    m_state = PlanState::Running;
}

void PlanTransfer::startSending(MAV_MISSION_TYPE type, std::vector<mavlink_mission_item_int_t> items)
{
    begin(type, true);
    m_items = std::move(items);
    m_totalCount = int(m_items.size());
    mavlink_mission_count_t count{};
    count.count = std::uint16_t(m_items.size());
    count.mission_type = std::uint8_t(type);
    say(count);
}

void PlanTransfer::startReading(MAV_MISSION_TYPE type)
{
    begin(type, false);
    mavlink_mission_request_list_t request{};
    request.mission_type = std::uint8_t(type);
    say(request);
}

void PlanTransfer::cancel()
{
    *this = {};
}

void PlanTransfer::say(PlanMessage message)
{
    m_last = std::move(message);
    m_attempt = 0;
    m_deadlineUs.reset();
}

void PlanTransfer::requestNext()
{
    if (m_doneCount == m_totalCount) {
        mavlink_mission_ack_t ack{};
        ack.type = MAV_MISSION_ACCEPTED;
        ack.mission_type = std::uint8_t(m_type);
        say(ack);
        m_state = PlanState::Done;
        return;
    }
    mavlink_mission_request_int_t request{};
    request.seq = std::uint16_t(m_doneCount);
    request.mission_type = std::uint8_t(m_type);
    say(request);
}

std::optional<PlanMessage> PlanTransfer::takeDue(std::int64_t nowUs)
{
    if (!m_last || (m_deadlineUs && nowUs < *m_deadlineUs))
        return std::nullopt;
    if (m_state != PlanState::Running) // the last word needs no answer
        return std::exchange(m_last, std::nullopt);
    if (m_attempt >= kMaxAttempts) {
        m_state = PlanState::NoAnswer;
        m_last.reset();
        return std::nullopt;
    }
    ++m_attempt;
    m_deadlineUs = nowUs + kAnswerTimeoutUs;
    return m_last;
}

void PlanTransfer::onMessage(const mavlink_message_t &message)
{
    if (m_state != PlanState::Running || message.compid != MAV_COMP_ID_AUTOPILOT1)
        return;
    const auto isOurs = [this](const auto &data) {
        return isForUs(data.target_system) && data.mission_type == m_type;
    };
    const auto sendItem = [this](int seq) {
        if (seq >= m_totalCount)
            return;
        mavlink_mission_item_int_t item = m_items[std::size_t(seq)];
        item.seq = std::uint16_t(seq);
        m_doneCount = std::max(m_doneCount, seq + 1);
        say(item);
    };

    switch (message.msgid) {
    case MAVLINK_MSG_ID_MISSION_REQUEST_INT: {
        mavlink_mission_request_int_t request;
        mavlink_msg_mission_request_int_decode(&message, &request);
        if (m_sending && isOurs(request))
            sendItem(request.seq);
        break;
    }
    case MAVLINK_MSG_ID_MISSION_REQUEST: {
        // Older autopilots ask this way and take the same answer.
        mavlink_mission_request_t request;
        mavlink_msg_mission_request_decode(&message, &request);
        if (m_sending && isOurs(request))
            sendItem(request.seq);
        break;
    }
    case MAVLINK_MSG_ID_MISSION_ACK: {
        mavlink_mission_ack_t ack;
        mavlink_msg_mission_ack_decode(&message, &ack);
        if (!isOurs(ack))
            break;
        if (ack.type != MAV_MISSION_ACCEPTED) {
            m_state = PlanState::Rejected;
            m_result = ack.type;
            m_last.reset();
        } else if (m_sending && m_doneCount == m_totalCount) {
            // An earlier one belongs to an older exchange.
            m_state = PlanState::Done;
            m_last.reset();
        }
        break;
    }
    case MAVLINK_MSG_ID_MISSION_COUNT: {
        mavlink_mission_count_t count;
        mavlink_msg_mission_count_decode(&message, &count);
        if (m_sending || !isOurs(count) || m_doneCount > 0)
            break;
        m_totalCount = count.count;
        requestNext();
        break;
    }
    case MAVLINK_MSG_ID_MISSION_ITEM_INT: {
        mavlink_mission_item_int_t item;
        mavlink_msg_mission_item_int_decode(&message, &item);
        if (m_sending || !isOurs(item) || item.seq != m_doneCount || m_doneCount >= m_totalCount)
            break;
        m_items.push_back(item);
        ++m_doneCount;
        requestNext();
        break;
    }
    default:
        break;
    }
}

} // namespace groundseen
