// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "coverage/camera_view.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace groundseen {

// How often to look at a video.
struct LookPace {
    double largestShift = 0; // between two looks, as a part of the picture
    std::int64_t shortestUs = 0;
    std::int64_t longestUs = 0;
};

// A place that goes through the whole picture is seen at least three times.
inline constexpr LookPace kUsualPace{.largestShift = 1.0 / 3, .shortestUs = 200'000, .longestUs = 1'000'000};
// At least six times.
inline constexpr LookPace kThoroughPace{.largestShift = 1.0 / 6, .shortestUs = 100'000, .longestUs = 500'000};

// The camera at a time of the video. Empty when nobody knows where it looked.
using VideoViewAt = std::function<std::optional<CameraView>(std::int64_t timeUs)>;

// Times of the video at which to look for people: often while the picture moves fast, seldom while it
// stands. Without the camera direction the pace is always the longest one.
[[nodiscard]] std::vector<std::int64_t> lookTimes(std::int64_t durationUs, const LookPace &pace,
                                                  const VideoViewAt &viewAt, const Ground &ground = {});

} // namespace groundseen
