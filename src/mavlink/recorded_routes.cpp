// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/recorded_routes.h"

namespace groundseen {

namespace {

// ArduPilot has room for less, so a bigger number comes from a damaged message.
constexpr int kMaxItems = 5000;

// A list travels in both directions, the drone is one of the two ends.
std::uint32_t droneOf(const mavlink_message_t &message, std::uint8_t targetSystemId)
{
    return message.compid == MAV_COMP_ID_AUTOPILOT1 ? message.sysid : targetSystemId;
}

} // namespace

void RecordedRoutes::read(const mavlink_message_t &message)
{
    switch (message.msgid) {
    case MAVLINK_MSG_ID_MISSION_COUNT: {
        mavlink_mission_count_t data;
        mavlink_msg_mission_count_decode(&message, &data);
        if (data.mission_type == MAV_MISSION_TYPE_MISSION && data.count <= kMaxItems)
            m_transfers[droneOf(message, data.target_system)].items.assign(data.count, std::nullopt);
        break;
    }
    case MAVLINK_MSG_ID_MISSION_ITEM_INT: {
        mavlink_mission_item_int_t data;
        mavlink_msg_mission_item_int_decode(&message, &data);
        const auto transfer = m_transfers.find(droneOf(message, data.target_system));
        if (data.mission_type == MAV_MISSION_TYPE_MISSION && transfer != m_transfers.end()
            && data.seq < transfer->second.items.size()) {
            transfer->second.items[data.seq] = data;
        }
        break;
    }
    case MAVLINK_MSG_ID_MISSION_ACK: {
        // Whoever receives the list confirms it, so a refused one does not count.
        mavlink_mission_ack_t data;
        mavlink_msg_mission_ack_decode(&message, &data);
        const auto transfer = m_transfers.find(droneOf(message, data.target_system));
        if (data.mission_type != MAV_MISSION_TYPE_MISSION || data.type != MAV_MISSION_ACCEPTED
            || transfer == m_transfers.end()) {
            break;
        }
        std::vector<mavlink_mission_item_int_t> items;
        for (const auto &item : transfer->second.items) {
            if (item)
                items.push_back(*item);
        }
        if (!items.empty() && items.size() == transfer->second.items.size())
            transfer->second.complete = groundseen::routeOf(items);
        break;
    }
    default:
        break;
    }
}

std::optional<ReadRoute> RecordedRoutes::routeOf(std::uint32_t systemId) const
{
    const auto transfer = m_transfers.find(systemId);
    if (transfer == m_transfers.end() || !transfer->second.complete
        || transfer->second.complete->route.points.empty()) {
        return std::nullopt;
    }
    return transfer->second.complete;
}

} // namespace groundseen
