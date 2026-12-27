// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace groundseen {

struct Vector3 {
    double east = 0;
    double north = 0;
    double up = 0;
};

// Directions of the camera axes. Right and down are the sides of the picture.
struct CameraAxes {
    Vector3 forward;
    Vector3 right;
    Vector3 down;
};

// Pitch is 0 at the horizon and -90 straight down. Heading 0 is north. With zero roll the
// top of the picture points up, or along the heading when the camera looks down.
[[nodiscard]] CameraAxes axesOf(double headingDeg, double pitchDeg, double rollDeg);

// One video frame: where the camera was and what it could see. Pixels are square.
struct CameraView {
    std::int64_t timestampUs = 0;
    GroundPoint position;
    double heightAboveHomeM = 0;
    CameraAxes axes;
    double focalPx = 1; // distance to the picture plane, measured in pixels
    double halfWidthPx = 0;
    double halfHeightPx = 0;
};

// Distance to the picture plane for a picture of the given width.
[[nodiscard]] double focalPxOf(double horizontalFovDeg, double imageWidthPx);

// How a place on the ground looks in one frame.
struct GroundLook {
    double cmPerPixel = 0;
    double angleDeg = 0;     // between the ray and the vertical: 0 is straight from above
    double directionDeg = 0; // from the place to the camera, 0 is north
};

// Empty when the place is outside the frame, or seen at such a low angle that nothing can be
// told about it.
[[nodiscard]] std::optional<GroundLook> lookAt(const CameraView &view, const GroundPoint &place);

// Corners of the ground area inside the frame. Empty when the camera sees no ground.
[[nodiscard]] std::vector<GroundPoint> footprintOf(const CameraView &view);

} // namespace groundseen
