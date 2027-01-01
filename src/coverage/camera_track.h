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
    // When it is set, the camera counts as on only at these times. Photos do not depend on it.
    std::optional<std::vector<TimeRange>> recorded;

    [[nodiscard]] bool isRecorded(std::int64_t timestampUs) const;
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

// The camera was zoomed, but the log has no view angle that follows it. What it filmed is then
// calculated with a wrong angle.
[[nodiscard]] bool isZoomNotReported(const VehicleData &vehicle);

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

// Where the camera was when it took a picture, for programs that work with pictures.
struct PicturePose {
    std::int64_t timestampUs = 0;
    GeoPoint place;
    double heightAboveHomeM = 0;
    std::optional<double> heightAboveSeaM;
    std::optional<double> directionDeg; // from the north, empty when the camera angle is unknown
    double horizontalFovDeg = 0;
};

// Empty when the position is unknown at this moment.
[[nodiscard]] std::optional<PicturePose> poseAt(const VehicleData &vehicle, const CameraSettings &settings,
                                                std::int64_t timestampUs);

} // namespace groundseen
