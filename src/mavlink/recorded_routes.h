// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mavlink/plan_items.h"

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace groundseen {

// Finds the routes that a ground station sent to a drone or read from it during a recording.
class RecordedRoutes
{
public:
    void read(const mavlink_message_t &message);

    // The last complete one of this drone.
    [[nodiscard]] std::optional<ReadRoute> routeOf(std::uint32_t systemId) const;

private:
    struct Transfer {
        std::vector<std::optional<mavlink_mission_item_int_t>> items;
        std::optional<ReadRoute> complete;
    };
    std::map<std::uint32_t, Transfer> m_transfers; // by the system id of the drone
};

} // namespace groundseen
