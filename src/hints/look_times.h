// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "coverage/camera_view.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace groundseen {

// The camera at a time of the video. Empty when nobody knows where it looked.
using VideoViewAt = std::function<std::optional<CameraView>(std::int64_t timeUs)>;

// Times of this part of the video at which to look for people: often while the picture moves fast, seldom while it
// stands. A place that goes through the whole picture is seen at least three times. Without the camera
// direction it is always once a second.
[[nodiscard]] std::vector<std::int64_t> lookTimes(std::int64_t fromUs, std::int64_t untilUs, const VideoViewAt &viewAt,
                                                  const Ground &ground = {});

} // namespace groundseen
