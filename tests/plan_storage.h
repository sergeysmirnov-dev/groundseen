// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mavlink/plan_transfer.h"
#include "mavlink/station.h"

#include <vector>

namespace groundseen {

inline constexpr std::uint8_t kDrone = 7;

template <typename Data, typename Encode>
mavlink_message_t fromDrone(Data data, Encode encode)
{
    data.target_system = kStationSystemId;
    mavlink_message_t message{};
    encode(kDrone, MAV_COMP_ID_AUTOPILOT1, &message, &data);
    return message;
}

inline mavlink_message_t requestFor(int seq, MAV_MISSION_TYPE type = MAV_MISSION_TYPE_MISSION)
{
    mavlink_mission_request_int_t request{};
    request.seq = std::uint16_t(seq);
    request.mission_type = std::uint8_t(type);
    return fromDrone(request, mavlink_msg_mission_request_int_encode);
}

inline mavlink_message_t ackOf(int result, MAV_MISSION_TYPE type = MAV_MISSION_TYPE_MISSION)
{
    mavlink_mission_ack_t ack{};
    ack.type = std::uint8_t(result);
    ack.mission_type = std::uint8_t(type);
    return fromDrone(ack, mavlink_msg_mission_ack_encode);
}

// The storage of an autopilot for one kind of list. It takes a list and gives it back.
class PlanStorage
{
public:
    explicit PlanStorage(MAV_MISSION_TYPE type = MAV_MISSION_TYPE_MISSION) : m_type(type) {}

    std::vector<mavlink_mission_item_int_t> stored;

    // Empty for messages about something else.
    std::vector<mavlink_message_t> answer(const mavlink_message_t &message)
    {
        if (typeOf(message) != m_type)
            return {};
        switch (message.msgid) {
        case MAVLINK_MSG_ID_MISSION_COUNT: {
            mavlink_mission_count_t count;
            mavlink_msg_mission_count_decode(&message, &count);
            m_expected = count.count;
            stored.clear();
            return {m_expected == 0 || result != MAV_MISSION_ACCEPTED ? ackOf(result, m_type) : requestFor(0, m_type)};
        }
        case MAVLINK_MSG_ID_MISSION_ITEM_INT: {
            mavlink_mission_item_int_t item;
            mavlink_msg_mission_item_int_decode(&message, &item);
            if (item.seq == stored.size())
                stored.push_back(item);
            return {stored.size() == m_expected ? ackOf(result, m_type) : requestFor(int(stored.size()), m_type)};
        }
        case MAVLINK_MSG_ID_MISSION_REQUEST_LIST: {
            mavlink_mission_count_t count{};
            count.count = std::uint16_t(stored.size());
            count.mission_type = std::uint8_t(m_type);
            return {fromDrone(count, mavlink_msg_mission_count_encode)};
        }
        case MAVLINK_MSG_ID_MISSION_REQUEST_INT: {
            mavlink_mission_request_int_t request;
            mavlink_msg_mission_request_int_decode(&message, &request);
            return {fromDrone(stored.at(request.seq), mavlink_msg_mission_item_int_encode)};
        }
        case MAVLINK_MSG_ID_MISSION_ACK:
            ++ackCount;
            return {};
        default:
            return {};
        }
    }

    int ackCount = 0;
    int result = MAV_MISSION_ACCEPTED;

private:
    // Reads whole messages: a single field may lie behind the end of a shortened one.
    static int typeOf(const mavlink_message_t &message)
    {
        const auto read = [&message](auto data, auto decode) {
            decode(&message, &data);
            return int(data.mission_type);
        };
        switch (message.msgid) {
        case MAVLINK_MSG_ID_MISSION_COUNT:
            return read(mavlink_mission_count_t{}, mavlink_msg_mission_count_decode);
        case MAVLINK_MSG_ID_MISSION_ITEM_INT:
            return read(mavlink_mission_item_int_t{}, mavlink_msg_mission_item_int_decode);
        case MAVLINK_MSG_ID_MISSION_REQUEST_LIST:
            return read(mavlink_mission_request_list_t{}, mavlink_msg_mission_request_list_decode);
        case MAVLINK_MSG_ID_MISSION_REQUEST_INT:
            return read(mavlink_mission_request_int_t{}, mavlink_msg_mission_request_int_decode);
        case MAVLINK_MSG_ID_MISSION_ACK:
            return read(mavlink_mission_ack_t{}, mavlink_msg_mission_ack_decode);
        default:
            return -1;
        }
    }

    MAV_MISSION_TYPE m_type;
    std::size_t m_expected = 0;
};

} // namespace groundseen
