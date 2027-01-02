// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/camera_angles.h"

#include <cmath>
#include <numbers>
#include <optional>

namespace groundseen {

namespace {

constexpr std::int64_t kLongestPauseUs = 1'000'000;

struct Lean {
    double rollDeg = 0;
    double pitchDeg = 0;
};

// How the drone leans, seen from a camera that is turned away from the nose.
std::optional<Lean> leanAt(const VehicleData &vehicle, const CameraAngleSample &angle)
{
    const AttitudeSample *before = vehicle.attitudes.latestAt(angle.timestampUs);
    if (!before || angle.timestampUs - before->timestampUs > kLongestPauseUs)
        return std::nullopt;
    Lean lean{before->rollDeg, before->pitchDeg};
    const AttitudeSample *after = vehicle.attitudes.nextAfter(angle.timestampUs);
    if (after && after->timestampUs - before->timestampUs < kLongestPauseUs) {
        const double share = double(angle.timestampUs - before->timestampUs)
            / double(after->timestampUs - before->timestampUs);
        lean = {std::lerp(before->rollDeg, after->rollDeg, share), std::lerp(before->pitchDeg, after->pitchDeg, share)};
    }
    const double yawRad = angle.yawDeg * std::numbers::pi / 180;
    return Lean{.rollDeg = lean.rollDeg * std::cos(yawRad) + lean.pitchDeg * std::sin(yawRad),
                .pitchDeg = lean.pitchDeg * std::cos(yawRad) - lean.rollDeg * std::sin(yawRad)};
}

} // namespace

void addCameraAngle(VehicleData &vehicle, const CameraAngleSample &angle)
{
    // A smaller lean is hard to tell from the camera turning by itself.
    constexpr double leastLeanDeg = 3;
    constexpr double sameShare = 0.25;
    constexpr std::int64_t longestStepUs = 3'000'000;

    vehicle.cameraAngles.append(angle);
    const std::optional<Lean> lean = angle.yawFromNorth ? std::nullopt : leanAt(vehicle, angle);
    if (!lean)
        return;
    CameraLean &seen = vehicle.cameraLean;
    const double leanDeg = lean->pitchDeg - seen.leanDeg;
    const double turnDeg = angle.pitchDeg - seen.pitchDeg;
    const bool isRecent = angle.timestampUs - seen.sinceUs <= longestStepUs;
    // A drone often leans slowly, so the lean adds up over several messages.
    if (isRecent && std::abs(leanDeg) < leastLeanDeg)
        return;
    if (isRecent && std::abs(turnDeg) < std::abs(leanDeg) * sameShare)
        ++seen.keptHorizon;
    else if (isRecent && std::abs(turnDeg + leanDeg) < std::abs(leanDeg) * sameShare)
        ++seen.movedAgainst;
    seen.sinceUs = angle.timestampUs;
    seen.leanDeg = lean->pitchDeg;
    seen.pitchDeg = angle.pitchDeg;
}

CameraAngleSample fromHorizon(const VehicleData &vehicle, const CameraAngleSample &angle)
{
    CameraAngleSample level = angle;
    if (angle.yawFromNorth || !vehicle.cameraLean.isFromBody())
        return level;
    if (const std::optional<Lean> lean = leanAt(vehicle, angle)) {
        level.rollDeg += lean->rollDeg;
        level.pitchDeg += lean->pitchDeg;
    }
    return level;
}

} // namespace groundseen
