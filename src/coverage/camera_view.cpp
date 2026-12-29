// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/camera_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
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

// Follows the straight line from a place to the camera.
bool isHidden(const CameraView &view, const GroundPoint &place, double placeHeightM, const Ground &ground)
{
    // Elevation files are wrong by a few metres, and this must not hide a place.
    constexpr double toleranceM = 5;
    if (ground.isFlat())
        return false;
    const double wayM = distanceBetween(place, view.position);
    for (double passedM = ground.stepM(); passedM < wayM; passedM += ground.stepM()) {
        const double share = passedM / wayM;
        const double rayM = std::lerp(placeHeightM, view.heightAboveHomeM, share);
        if (rayM > ground.highestM())
            return false;
        const GroundPoint below{.eastM = std::lerp(place.eastM, view.position.eastM, share),
                                .northM = std::lerp(place.northM, view.position.northM, share)};
        if (ground.heightM(below) > rayM + toleranceM)
            return true;
    }
    return false;
}

// Where a ray meets uneven ground. The ray must point below the horizon.
GroundPoint hitOf(const CameraView &view, const Vector3 &ray, const Ground &ground)
{
    const auto isAbove = [&](double fallM) {
        return view.heightAboveHomeM - fallM > ground.heightM(hitOf(view, ray, fallM));
    };
    // The ray reaches the lowest ground at the latest.
    const double lastFallM = view.heightAboveHomeM - ground.lowestM();
    const double slope = -ray.up / std::hypot(ray.east, ray.north);
    const double stepM = std::clamp(slope * ground.stepM() / 2, 0.1, std::max(lastFallM, 0.1));
    double fallM = 0;
    while (fallM + stepM < lastFallM && isAbove(fallM + stepM))
        fallM += stepM;
    double endM = std::min(fallM + stepM, lastFallM);
    for (int i = 0; i < 14; ++i) {
        const double middleM = (fallM + endM) / 2;
        (isAbove(middleM) ? fallM : endM) = middleM;
    }
    return hitOf(view, ray, endM);
}

Vector3 wayTo(const CameraView &view, const GroundPoint &place, double placeHeightM)
{
    return {.east = place.eastM - view.position.eastM,
            .north = place.northM - view.position.northM,
            .up = placeHeightM - view.heightAboveHomeM};
}

std::optional<PicturePoint> visiblePointOf(const CameraView &view, const GroundPoint &place, double placeHeightM,
                                           const Ground &ground)
{
    const Vector3 toPlace = wayTo(view, place, placeHeightM);
    const double depthM = dot(toPlace, view.axes.forward);
    if (toPlace.up >= 0 || depthM <= 0)
        return std::nullopt;

    const PicturePoint point{.x = dot(toPlace, view.axes.right) / depthM * view.focalPx,
                             .y = dot(toPlace, view.axes.down) / depthM * view.focalPx};
    if (std::abs(point.x) > view.halfWidthPx || std::abs(point.y) > view.halfHeightPx)
        return std::nullopt;
    if (-toPlace.up / depthM < kMinSlope || isHidden(view, place, placeHeightM, ground))
        return std::nullopt;
    return point;
}

// How far a ray points below the lowest useful one. It changes evenly across the picture.
double depthBelowLimit(const CameraView &view, const PicturePoint &point)
{
    return -rayThrough(view, point).up - kMinSlope * view.focalPx;
}

// Corners of the part of the picture that is not too close to the horizon.
std::vector<PicturePoint> usefulPartOf(const CameraView &view)
{
    const double w = view.halfWidthPx;
    const double h = view.halfHeightPx;
    const std::array<PicturePoint, 4> corners{{{-w, -h}, {w, -h}, {w, h}, {-w, h}}};

    // The limit is a straight line that cuts the frame.
    std::vector<PicturePoint> part;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const PicturePoint &a = corners[i];
        const PicturePoint &b = corners[(i + 1) % corners.size()];
        const double depthA = depthBelowLimit(view, a);
        const double depthB = depthBelowLimit(view, b);
        if (depthA >= 0)
            part.push_back(a);
        if ((depthA >= 0) != (depthB >= 0)) {
            const double share = depthA / (depthA - depthB);
            part.push_back({a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share});
        }
    }
    return part;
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

std::optional<GroundLook> lookAt(const CameraView &view, const GroundPoint &place, const Ground &ground)
{
    return lookAt(view, place, ground, ground.heightM(place));
}

std::optional<GroundLook> lookAt(const CameraView &view, const GroundPoint &place, const Ground &ground,
                                 double placeHeightM)
{
    const std::optional<PicturePoint> seen = visiblePointOf(view, place, placeHeightM, ground);
    if (!seen)
        return std::nullopt;
    const PicturePoint point = *seen;
    const Vector3 toPlace = wayTo(view, place, placeHeightM);
    const double heightM = -toPlace.up;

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

std::optional<PicturePlace> pictureOf(const CameraView &view, const GroundPoint &place, const Ground &ground)
{
    const std::optional<PicturePoint> point = visiblePointOf(view, place, ground.heightM(place), ground);
    if (!point)
        return std::nullopt;
    return PicturePlace{.right = (point->x / view.halfWidthPx + 1) / 2, .down = (point->y / view.halfHeightPx + 1) / 2};
}

std::optional<GroundPoint> groundOf(const CameraView &view, const PicturePlace &place, const Ground &ground)
{
    const double heightM = view.heightAboveHomeM - ground.heightM(view.position);
    const PicturePoint point{.x = (place.right * 2 - 1) * view.halfWidthPx, .y = (place.down * 2 - 1) * view.halfHeightPx};
    if (heightM <= 0 || depthBelowLimit(view, point) < 0)
        return std::nullopt;
    const Vector3 ray = rayThrough(view, point);
    return ground.isFlat() ? hitOf(view, ray, heightM) : hitOf(view, ray, ground);
}

std::vector<GroundPoint> footprintOf(const CameraView &view, const Ground &ground)
{
    const double heightM = view.heightAboveHomeM - ground.heightM(view.position);
    std::vector<GroundPoint> footprint;
    if (heightM <= 0)
        return footprint;
    for (const PicturePoint &point : usefulPartOf(view)) {
        const Vector3 ray = rayThrough(view, point);
        footprint.push_back(ground.isFlat() ? hitOf(view, ray, heightM) : hitOf(view, ray, ground));
    }
    return footprint;
}

std::vector<GroundPoint> reachOf(const CameraView &view, const Ground &ground)
{
    // On uneven ground the farthest place may lie between two corners.
    constexpr int raysPerSide = 8;
    const std::vector<PicturePoint> part = usefulPartOf(view);
    if (part.empty() || view.heightAboveHomeM <= ground.heightM(view.position))
        return {};
    constexpr double infinity = std::numeric_limits<double>::infinity();
    GroundPoint southWest{infinity, infinity};
    GroundPoint northEast{-infinity, -infinity};
    for (std::size_t i = 0; i < part.size(); ++i) {
        const PicturePoint &a = part[i];
        const PicturePoint &b = part[(i + 1) % part.size()];
        for (int ray = 0; ray < raysPerSide; ++ray) {
            const double share = double(ray) / raysPerSide;
            const PicturePoint point{std::lerp(a.x, b.x, share), std::lerp(a.y, b.y, share)};
            const GroundPoint hit = hitOf(view, rayThrough(view, point), ground);
            southWest = {std::min(southWest.eastM, hit.eastM), std::min(southWest.northM, hit.northM)};
            northEast = {std::max(northEast.eastM, hit.eastM), std::max(northEast.northM, hit.northM)};
        }
    }
    const double eastM = (northEast.eastM - southWest.eastM) / 10;
    const double northM = (northEast.northM - southWest.northM) / 10;
    return {{southWest.eastM - eastM, southWest.northM - northM}, {northEast.eastM + eastM, northEast.northM + northM}};
}

} // namespace groundseen
