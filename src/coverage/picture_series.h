// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "coverage/camera_track.h"

#include <span>

namespace groundseen {

// Which pictures of a video are enough to make a map of the ground.
struct PictureSeries {
    TimeRange range;
    double stepM = 10;             // between two pictures, so a hovering drone gives only one
    std::vector<GroundPoint> site; // empty: everything that was filmed in the air
};

// Where each picture of the series was taken, in the order of time.
[[nodiscard]] std::vector<PicturePose> posesOf(const VehicleData &vehicle, const CameraSettings &settings,
                                               const LocalFrame &frame, const PictureSeries &series,
                                               const Ground &ground = {});

// A step that leaves 80% of a picture in the next one, for the usual height in this time. Programs
// that build maps ask for this much. Empty when the drone was not in the air.
[[nodiscard]] std::optional<double> usualStepM(const VehicleData &vehicle, const CameraSettings &settings,
                                               const TimeRange &range);

} // namespace groundseen
