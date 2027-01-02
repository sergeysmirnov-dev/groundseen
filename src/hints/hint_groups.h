// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/time_range.h"
#include "coverage/camera_view.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace groundseen {

// Where and when one hint was seen.
struct HintSpot {
    TimeRange range;
    std::optional<GroundPoint> place; // empty while the direction of the camera is unknown
};

// Puts hints that are close together into groups, so that a crowd is one thing on the list and hides
// nobody who is alone. A few hints are not a group, each of them stays alone. The spots must be sorted
// by the start of their time, and the groups come in the same order. Later spots join a group or begin
// a new one, the groups before do not change.
[[nodiscard]] std::vector<std::vector<std::size_t>> groupsOf(const std::vector<HintSpot> &spots);

} // namespace groundseen
