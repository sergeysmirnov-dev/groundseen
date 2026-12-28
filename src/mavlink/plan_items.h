// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/route.h"

#include <mavlink/ardupilotmega/mavlink.h>

#include <span>
#include <vector>

namespace groundseen {

// Conversion between plans of this program and the lists that ArduPilot stores. Numbers of
// items and addresses are filled in when the items are sent.

[[nodiscard]] std::vector<mavlink_mission_item_int_t> itemsOf(const Route &route);

struct ReadRoute {
    Route route;
    // Items that this program cannot show, for example a delay or a camera command.
    int skippedCount = 0;
};
[[nodiscard]] ReadRoute routeOf(std::span<const mavlink_mission_item_int_t> items);

// An area that the drone must not leave. Without corners the list is empty and removes the
// fence from the autopilot.
[[nodiscard]] std::vector<mavlink_mission_item_int_t> fenceItemsOf(std::span<const GeoPoint> corners);

} // namespace groundseen
