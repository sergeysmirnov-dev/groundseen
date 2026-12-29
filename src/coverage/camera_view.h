// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "core/ground.h"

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

// Empty when the place is outside the frame, hidden behind a hill, or seen at such a low angle
// that nothing can be told about it. The size of a pixel is that on level ground.
[[nodiscard]] std::optional<GroundLook> lookAt(const CameraView &view, const GroundPoint &place,
                                               const Ground &ground = {});
// The same when the height of the place is already known: many frames look at one place.
[[nodiscard]] std::optional<GroundLook> lookAt(const CameraView &view, const GroundPoint &place,
                                               const Ground &ground, double placeHeightM);

// A point of the picture from its top left corner. Each side of the picture is 1.
struct PicturePlace {
    double right = 0;
    double down = 0;
};

// Where a place on the ground is in the picture. Empty when lookAt() gives nothing.
[[nodiscard]] std::optional<PicturePlace> pictureOf(const CameraView &view, const GroundPoint &place,
                                                    const Ground &ground = {});
// What the picture shows at this point. Empty at the horizon and above it.
[[nodiscard]] std::optional<GroundPoint> groundOf(const CameraView &view, const PicturePlace &point,
                                                  const Ground &ground = {});

// Corners of the ground area inside the frame. Empty when the camera sees no ground.
[[nodiscard]] std::vector<GroundPoint> footprintOf(const CameraView &view, const Ground &ground = {});

// Two opposite corners of a rectangle with all places in the frame and a little more.
[[nodiscard]] std::vector<GroundPoint> reachOf(const CameraView &view, const Ground &ground);

} // namespace groundseen
