// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/picture_series.h"

#include "core/area.h"

#include <algorithm>
#include <cmath>

namespace groundseen {

namespace {

constexpr std::int64_t kLookEveryUs = 100'000;
// The same as for the coverage: lower than this the drone stands on the ground.
constexpr double kMinHeightM = 2;
// Positions in a log are rounded to a centimetre.
constexpr double kStepRoundingM = 0.02;

bool shows(const CameraView &view, std::span<const GroundPoint> site, const Ground &ground)
{
    const auto isInside = [&site](const GroundPoint &point) { return contains(site, point); };
    const std::optional<GroundPoint> middle = groundOf(view, {0.5, 0.5}, ground);
    return (middle && isInside(*middle)) || std::ranges::any_of(footprintOf(view, ground), isInside)
        || std::ranges::any_of(site, [&](const GroundPoint &corner) { return pictureOf(view, corner, ground).has_value(); });
}

} // namespace

std::vector<PicturePose> posesOf(const VehicleData &vehicle, const CameraSettings &settings, const LocalFrame &frame,
                                 const PictureSeries &series, const Ground &ground)
{
    std::vector<PicturePose> poses;
    std::optional<GroundPoint> last;
    for (std::int64_t timeUs = series.range.startUs; timeUs <= series.range.endUs; timeUs += kLookEveryUs) {
        const std::optional<PicturePose> pose = poseAt(vehicle, settings, timeUs);
        if (!pose)
            continue;
        const GroundPoint place = frame.toGround(pose->place);
        if (last && std::hypot(place.eastM - last->eastM, place.northM - last->northM) < series.stepM - kStepRoundingM)
            continue;
        if (pose->heightAboveHomeM - ground.heightM(place) < kMinHeightM)
            continue;
        if (series.site.size() >= 3) {
            // Without the camera angle only the place of the drone can tell.
            const std::optional<CameraView> view = viewAt(vehicle, settings, frame, timeUs, ground);
            if (view ? !shows(*view, series.site, ground) : !contains(series.site, place))
                continue;
        }
        poses.push_back(*pose);
        last = place;
    }
    return poses;
}

std::optional<double> usualStepM(const VehicleData &vehicle, const CameraSettings &settings, const TimeRange &range)
{
    constexpr double sharedPart = 0.8;
    std::vector<double> sides;
    for (std::int64_t timeUs = range.startUs; timeUs <= range.endUs; timeUs += 1'000'000) {
        const std::optional<PicturePose> pose = poseAt(vehicle, settings, timeUs);
        if (pose && pose->heightAboveHomeM >= kMinHeightM) {
            sides.push_back(pose->heightAboveHomeM * settings.imageHeightPx
                            / focalPxOf(pose->horizontalFovDeg, settings.imageWidthPx));
        }
    }
    if (sides.empty())
        return std::nullopt;
    const auto middle = sides.begin() + std::ptrdiff_t(sides.size() / 2);
    std::ranges::nth_element(sides, middle);
    return *middle * (1 - sharedPart);
}

} // namespace groundseen
