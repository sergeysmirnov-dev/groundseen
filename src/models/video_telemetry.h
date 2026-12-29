// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"
#include "video/video_index.h"

#include <cstdint>
#include <optional>

// A flight from the telemetry inside a video. Without positions there is none.
[[nodiscard]] std::optional<groundseen::VehicleData> vehicleIn(const video::VideoIndex &index);

// When the first picture was taken, by the clock of the telemetry inside the video.
[[nodiscard]] std::optional<std::int64_t> firstPictureUs(const video::VideoIndex &index);
