// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mavlink/plan_items.h"

#include <cmath>

namespace groundseen {

namespace {

mavlink_mission_item_int_t itemOf(int command, int frame, MAV_MISSION_TYPE type)
{
    mavlink_mission_item_int_t item{};
    item.command = std::uint16_t(command);
    item.frame = std::uint8_t(frame);
    item.autocontinue = 1;
    item.mission_type = std::uint8_t(type);
    return item;
}

void setPlace(mavlink_mission_item_int_t &item, const GeoPoint &place)
{
    item.x = std::int32_t(std::lround(place.latitudeDeg * 1e7));
    item.y = std::int32_t(std::lround(place.longitudeDeg * 1e7));
}

} // namespace

std::vector<mavlink_mission_item_int_t> itemsOf(const Route &route)
{
    if (route.points.empty())
        return {};
    const auto add = [](auto &items, int command, int frame) -> mavlink_mission_item_int_t & {
        return items.emplace_back(itemOf(command, frame, MAV_MISSION_TYPE_MISSION));
    };
    std::vector<mavlink_mission_item_int_t> items;
    // ArduPilot keeps its home position in the first item and replaces what is sent there.
    setPlace(add(items, MAV_CMD_NAV_WAYPOINT, MAV_FRAME_GLOBAL), route.points.front().place);
    add(items, MAV_CMD_NAV_TAKEOFF, MAV_FRAME_GLOBAL_RELATIVE_ALT).z = float(route.points.front().heightM);
    if (route.speedMps > 0) {
        mavlink_mission_item_int_t &speed = add(items, MAV_CMD_DO_CHANGE_SPEED, MAV_FRAME_GLOBAL_RELATIVE_ALT);
        speed.param1 = SPEED_TYPE_GROUNDSPEED;
        speed.param2 = float(route.speedMps);
    }
    for (const RoutePoint &point : route.points) {
        mavlink_mission_item_int_t &item = add(items, MAV_CMD_NAV_WAYPOINT, MAV_FRAME_GLOBAL_RELATIVE_ALT);
        setPlace(item, point.place);
        item.z = float(point.heightM);
    }
    if (route.returnsHome)
        add(items, MAV_CMD_NAV_RETURN_TO_LAUNCH, MAV_FRAME_GLOBAL_RELATIVE_ALT);
    return items;
}

ReadRoute routeOf(std::span<const mavlink_mission_item_int_t> items)
{
    ReadRoute result;
    result.route.returnsHome = false;
    for (std::size_t i = 1; i < items.size(); ++i) { // the first one is the home position
        const mavlink_mission_item_int_t &item = items[i];
        const bool aboveHome =
            item.frame == MAV_FRAME_GLOBAL_RELATIVE_ALT || item.frame == MAV_FRAME_GLOBAL_RELATIVE_ALT_INT;
        switch (item.command) {
        case MAV_CMD_NAV_TAKEOFF:
            // Known from the first point, so nothing is lost.
            continue;
        case MAV_CMD_NAV_WAYPOINT:
            // Other frames count the height from the sea or from the terrain.
            if (!aboveHome || !std::isfinite(item.z) || (item.x == 0 && item.y == 0))
                break;
            result.route.points.push_back(
                {.place = {.latitudeDeg = item.x / 1e7, .longitudeDeg = item.y / 1e7}, .heightM = item.z});
            if (item.param1 > 0)
                break; // a stop at the point
            continue;
        case MAV_CMD_DO_CHANGE_SPEED:
            // Only one speed for the whole route is supported.
            if (!result.route.points.empty() || !(item.param2 > 0))
                break;
            result.route.speedMps = item.param2;
            continue;
        case MAV_CMD_NAV_RETURN_TO_LAUNCH:
            result.route.returnsHome = true;
            continue;
        default:
            break;
        }
        ++result.skippedCount;
    }
    return result;
}

std::vector<mavlink_mission_item_int_t> fenceItemsOf(std::span<const GeoPoint> corners)
{
    std::vector<mavlink_mission_item_int_t> items;
    for (const GeoPoint &corner : corners) {
        mavlink_mission_item_int_t &item = items.emplace_back(
            itemOf(MAV_CMD_NAV_FENCE_POLYGON_VERTEX_INCLUSION, MAV_FRAME_GLOBAL, MAV_MISSION_TYPE_FENCE));
        setPlace(item, corner);
        item.param1 = float(corners.size());
    }
    return items;
}

} // namespace groundseen
