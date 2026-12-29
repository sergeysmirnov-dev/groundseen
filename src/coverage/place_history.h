// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/time_range.h"
#include "coverage/camera_track.h"

#include <cstddef>
#include <span>
#include <vector>

namespace groundseen {

// A period when a place stayed in the frame, or one photo.
struct PlaceMoment {
    std::size_t track = 0; // number of the flight
    TimeRange range;
    std::int64_t bestUs = 0; // the moment to look at
    GroundLook best;
};

struct PlaceHistory {
    std::vector<PlaceMoment> moments; // the finest detail first
    // How many of 9 directions the place was filmed from with the required detail:
    // 8 compass directions and from above.
    int directionCount = 0;
};

// Several flights are counted together. Their tracks have the same frame.
[[nodiscard]] PlaceHistory historyOf(std::span<const CameraTrack> tracks, const GroundPoint &place,
                                     double requiredCmPerPixel, const Ground &ground = {});

} // namespace groundseen
