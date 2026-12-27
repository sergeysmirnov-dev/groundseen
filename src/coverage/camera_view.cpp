// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/camera_view.h"

#include "coverage/ground.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace groundseen {

namespace {

constexpr double kRadiansPerDegree = std::numbers::pi / 180;

// Rays closer than about 10 degrees to the horizon are left out: a small error of the
// camera angle moves such a place by tens of metres.
const double kMinSlope = std::tan(10 * kRadiansPerDegree);

double dot(const Vector3 &a, const Vector3 &b)
{
    return a.east * b.east + a.north * b.north + a.up * b.up;
}

// Points of the picture are measured in pixels from its centre, right and down.
struct PicturePoint {
    double x = 0;
    double y = 0;
};

Vector3 rayThrough(const CameraView &view, const PicturePoint &point)
{
    const auto &[forward, right, down] = view.axes;
    return {
        .east = forward.east * view.focalPx + right.east * point.x + down.east * point.y,
        .north = forward.north * view.focalPx + right.north * point.x + down.north * point.y,
        .up = forward.up * view.focalPx + right.up * point.x + down.up * point.y,
    };
}

// The ray must point below the horizon.
GroundPoint hitOf(const CameraView &view, const Vector3 &ray, double heightAboveGroundM)
{
    const double scale = heightAboveGroundM / -ray.up;
    return {.eastM = view.position.eastM + ray.east * scale,
            .northM = view.position.northM + ray.north * scale};
}

double distanceBetween(const GroundPoint &a, const GroundPoint &b)
{
    return std::hypot(a.eastM - b.eastM, a.northM - b.northM);
}

} // namespace

CameraAxes axesOf(double headingDeg, double pitchDeg, double rollDeg)
{
    const double ch = std::cos(headingDeg * kRadiansPerDegree);
    const double sh = std::sin(headingDeg * kRadiansPerDegree);
    const double cp = std::cos(pitchDeg * kRadiansPerDegree);
    const double sp = std::sin(pitchDeg * kRadiansPerDegree);
    const double cr = std::cos(rollDeg * kRadiansPerDegree);
    const double sr = std::sin(rollDeg * kRadiansPerDegree);
    return {
        .forward = {.east = sh * cp, .north = ch * cp, .up = sp},
        .right = {.east = sh * sp * sr + ch * cr, .north = ch * sp * sr - sh * cr, .up = -cp * sr},
        .down = {.east = sh * sp * cr - ch * sr, .north = ch * sp * cr + sh * sr, .up = -cp * cr},
    };
}

double focalPxOf(double horizontalFovDeg, double imageWidthPx)
{
    return imageWidthPx / 2 / std::tan(horizontalFovDeg * kRadiansPerDegree / 2);
}

std::optional<GroundLook> lookAt(const CameraView &view, const GroundPoint &place)
{
    const double heightM = view.heightAboveHomeM - groundHeightAboveHomeM(place);
    const Vector3 toPlace{.east = place.eastM - view.position.eastM,
                          .north = place.northM - view.position.northM,
                          .up = -heightM};
    const double depthM = dot(toPlace, view.axes.forward);
    if (heightM <= 0 || depthM <= 0)
        return std::nullopt;

    const PicturePoint point{.x = dot(toPlace, view.axes.right) / depthM * view.focalPx,
                             .y = dot(toPlace, view.axes.down) / depthM * view.focalPx};
    if (std::abs(point.x) > view.halfWidthPx || std::abs(point.y) > view.halfHeightPx)
        return std::nullopt;
    if (heightM / depthM < kMinSlope)
        return std::nullopt;

    // A pixel covers the ground between its ray and the rays of its neighbours. Near the
    // horizon the neighbour may point above it, so the one below is taken.
    const double stepDown = view.axes.down.up < 0 ? 1 : -1;
    const double stepRight = view.axes.right.up < 0 ? 1 : -1;
    const GroundPoint nextX = hitOf(view, rayThrough(view, {point.x + stepRight, point.y}), heightM);
    const GroundPoint nextY = hitOf(view, rayThrough(view, {point.x, point.y + stepDown}), heightM);
    const double pixelM = std::max(distanceBetween(place, nextX), distanceBetween(place, nextY));

    const double directionDeg = std::atan2(-toPlace.east, -toPlace.north) / kRadiansPerDegree;
    return GroundLook{
        .cmPerPixel = pixelM * 100,
        .angleDeg = std::atan2(std::hypot(toPlace.east, toPlace.north), heightM) / kRadiansPerDegree,
        .directionDeg = directionDeg < 0 ? directionDeg + 360 : directionDeg,
    };
}

std::vector<GroundPoint> footprintOf(const CameraView &view)
{
    const double heightM = view.heightAboveHomeM - groundHeightAboveHomeM(view.position);
    if (heightM <= 0)
        return {};

    const double w = view.halfWidthPx;
    const double h = view.halfHeightPx;
    const std::array<PicturePoint, 4> corners{{{-w, -h}, {w, -h}, {w, h}, {-w, h}}};

    // How far a ray points below the lowest useful one. It changes evenly across the
    // picture, so the limit is a straight line that cuts the frame.
    const auto depth = [&view](const PicturePoint &point) {
        return -rayThrough(view, point).up - kMinSlope * view.focalPx;
    };
    std::vector<GroundPoint> footprint;
    const auto add = [&](const PicturePoint &point) {
        footprint.push_back(hitOf(view, rayThrough(view, point), heightM));
    };
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const PicturePoint &a = corners[i];
        const PicturePoint &b = corners[(i + 1) % corners.size()];
        const double depthA = depth(a);
        const double depthB = depth(b);
        if (depthA >= 0)
            add(a);
        if ((depthA >= 0) != (depthB >= 0)) {
            const double share = depthA / (depthA - depthB);
            add({a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share});
        }
    }
    return footprint;
}

} // namespace groundseen
