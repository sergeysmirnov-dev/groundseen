// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"
#include "coverage/camera_view.h"

#include <optional>
#include <vector>

namespace groundseen {

enum class CameraMount {
    Gimbal,       // the angles are in the log
    StraightDown, // a gimbal kept the camera vertical
    FixedDown,    // looks down and tilts together with the drone
};

struct CameraSettings {
    CameraMount mount = CameraMount::Gimbal;
    double horizontalFovDeg = 70; // for video it is often smaller than for photos
    bool fovFromLog = true;       // when the log has the angle, it wins: it follows the zoom
    int imageWidthPx = 3840;
    int imageHeightPx = 2160;
    bool onlyPhotos = false; // that the autopilot reported
};

// What the camera saw during the flight: every photo, or several frames a second. Without
// photos the whole time in the air counts as filmed, because a log rarely says when the camera
// was recording.
struct CameraTrack {
    LocalFrame frame;
    std::vector<CameraView> views;
    bool onlyPhotos = false;
    int photosWithoutAngle = 0; // they are missing from the views
    // Time that is missing from the views.
    double withoutPositionS = 0;
    double withoutAngleS = 0;
};

// The local frame of a flight begins at its first position.
[[nodiscard]] LocalFrame frameOf(const VehicleData &vehicle);

[[nodiscard]] CameraTrack cameraTrackOf(const VehicleData &vehicle, const CameraSettings &settings,
                                        const Ground &ground = {});

// Where another flight counts its metres and heights from. The heights of a flight begin at its
// own takeoff point, which may be higher or lower.
struct TrackOrigin {
    LocalFrame frame;
    double takeoffHeightM = 0;
};

// The same in the frame of another flight, to count both together.
[[nodiscard]] CameraTrack cameraTrackOf(const VehicleData &vehicle, const CameraSettings &settings,
                                        const Ground &ground, const TrackOrigin &origin);

// Empty when the position or the camera angle is unknown at this moment.
[[nodiscard]] std::optional<CameraView> viewAt(const VehicleData &vehicle, const CameraSettings &settings,
                                               const LocalFrame &frame, std::int64_t timestampUs,
                                               const Ground &ground = {});

} // namespace groundseen
