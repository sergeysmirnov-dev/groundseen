// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/camera_track.h"

#include "core/camera_angles.h"
#include "core/link_quality.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace groundseen {

namespace {

constexpr std::int64_t kStepUs = 200'000;
// Lower than this the drone stands on the ground or has just left it.
constexpr double kMinHeightM = 2;

// The last sample before the moment, unless it is too old to be true.
template <typename Sample>
const Sample *freshAt(const TimeSeries<Sample> &series, std::int64_t timestampUs)
{
    const Sample *sample = series.latestAt(timestampUs);
    return sample && timestampUs - sample->timestampUs < kLinkTimeoutUs ? sample : nullptr;
}

// The newest message of a live flight has no next one yet.
enum class AfterLast { Unknown, Stays };

// Value between two neighbouring samples. A drone passes metres between two messages.
template <typename Sample>
std::optional<double> valueAt(const TimeSeries<Sample> &series, std::int64_t timestampUs,
                              double Sample::*field, AfterLast afterLast = AfterLast::Unknown)
{
    const Sample *before = series.latestAt(timestampUs);
    if (!before)
        return std::nullopt;
    if (before->timestampUs == timestampUs)
        return before->*field;
    const Sample *after = series.nextAfter(timestampUs);
    if (!after && afterLast == AfterLast::Stays && timestampUs - before->timestampUs < kLinkTimeoutUs)
        return before->*field;
    if (!after || after->timestampUs - before->timestampUs >= kLinkTimeoutUs)
        return std::nullopt;
    const double share = double(timestampUs - before->timestampUs)
        / double(after->timestampUs - before->timestampUs);
    return before->*field + (after->*field - before->*field) * share;
}

struct Place {
    GroundPoint position;
    double heightAboveHomeM = 0;
};

struct GeoPlace {
    GeoPoint position;
    double heightAboveHomeM = 0;
};

std::optional<GeoPlace> geoPlaceAt(const VehicleData &vehicle, std::int64_t timestampUs,
                                   AfterLast afterLast = AfterLast::Unknown)
{
    // Without a satellite fix the autopilot repeats an old position.
    const GpsSample *gps = vehicle.gps.latestAt(timestampUs);
    if (gps && !gps->hasFix)
        return std::nullopt;
    const auto latitudeDeg = valueAt(vehicle.positions, timestampUs, &PositionSample::latitudeDeg, afterLast);
    const auto longitudeDeg = valueAt(vehicle.positions, timestampUs, &PositionSample::longitudeDeg, afterLast);
    const auto heightM = valueAt(vehicle.motion, timestampUs, &MotionSample::altitudeAboveHomeM, afterLast);
    if (!latitudeDeg || !longitudeDeg || !heightM)
        return std::nullopt;
    return GeoPlace{.position = {*latitudeDeg, *longitudeDeg}, .heightAboveHomeM = *heightM};
}

std::optional<Place> placeAt(const VehicleData &vehicle, const LocalFrame &frame, std::int64_t timestampUs,
                             AfterLast afterLast = AfterLast::Unknown)
{
    const std::optional<GeoPlace> place = geoPlaceAt(vehicle, timestampUs, afterLast);
    if (!place)
        return std::nullopt;
    return Place{.position = frame.toGround(place->position), .heightAboveHomeM = place->heightAboveHomeM};
}

std::optional<CameraAxes> axesAt(const VehicleData &vehicle, CameraMount mount, std::int64_t timestampUs)
{
    const AttitudeSample *attitude = freshAt(vehicle.attitudes, timestampUs);
    switch (mount) {
    case CameraMount::Gimbal: {
        const CameraAngleSample *angle = freshAt(vehicle.cameraAngles, timestampUs);
        if (!angle || (!angle->yawFromNorth && !attitude))
            return std::nullopt;
        const double headingDeg = angle->yawDeg + (angle->yawFromNorth ? 0 : attitude->headingDeg);
        const CameraAngleSample level = fromHorizon(vehicle, *angle);
        return axesOf(headingDeg, level.pitchDeg, level.rollDeg);
    }
    case CameraMount::StraightDown:
        if (attitude)
            return axesOf(attitude->headingDeg, -90, 0);
        break;
    case CameraMount::FixedDown:
        if (attitude) {
            const CameraAxes body = axesOf(attitude->headingDeg, attitude->pitchDeg, attitude->rollDeg);
            const Vector3 &nose = body.forward;
            return CameraAxes{.forward = body.down,
                              .right = body.right,
                              .down = {.east = -nose.east, .north = -nose.north, .up = -nose.up}};
        }
        break;
    }
    return std::nullopt;
}

double fovAt(const VehicleData &vehicle, const CameraSettings &settings, std::int64_t timestampUs)
{
    const CameraFovSample *sample = settings.fovFromLog ? vehicle.cameraFovs.latestAt(timestampUs) : nullptr;
    return sample ? sample->horizontalDeg : settings.horizontalFovDeg;
}

// The top of the picture helps when the camera looks straight down.
double directionOf(const CameraAxes &axes)
{
    const double direction = std::atan2(axes.forward.east - axes.down.east, axes.forward.north - axes.down.north)
        * 180 / std::numbers::pi;
    return direction < 0 ? direction + 360 : direction;
}

CameraView viewOf(const VehicleData &vehicle, const CameraSettings &settings, const Place &place,
                  const CameraAxes &axes, std::int64_t timestampUs)
{
    return {
        .timestampUs = timestampUs,
        .position = place.position,
        .heightAboveHomeM = place.heightAboveHomeM,
        .axes = axes,
        .focalPx = focalPxOf(fovAt(vehicle, settings, timestampUs), settings.imageWidthPx),
        .halfWidthPx = settings.imageWidthPx / 2.0,
        .halfHeightPx = settings.imageHeightPx / 2.0,
    };
}

bool isInAir(const Place &place, const Ground &ground)
{
    return place.heightAboveHomeM - ground.heightM(place.position) >= kMinHeightM;
}

} // namespace

bool CameraSettings::isRecorded(std::int64_t timestampUs) const
{
    return !recorded
        || std::ranges::any_of(*recorded, [timestampUs](const TimeRange &range) { return contains(range, timestampUs); });
}

std::optional<CameraView> viewAt(const VehicleData &vehicle, const CameraSettings &settings,
                                 const LocalFrame &frame, std::int64_t timestampUs, const Ground &ground)
{
    const std::optional<Place> place = placeAt(vehicle, frame, timestampUs, AfterLast::Stays);
    if (!place || !isInAir(*place, ground))
        return std::nullopt;
    const std::optional<CameraAxes> axes = axesAt(vehicle, settings.mount, timestampUs);
    if (!axes)
        return std::nullopt;
    return viewOf(vehicle, settings, *place, *axes, timestampUs);
}

std::optional<PicturePose> poseAt(const VehicleData &vehicle, const CameraSettings &settings, std::int64_t timestampUs)
{
    const std::optional<GeoPlace> place = geoPlaceAt(vehicle, timestampUs);
    if (!place)
        return std::nullopt;
    PicturePose pose{
        .timestampUs = timestampUs,
        .place = place->position,
        .heightAboveHomeM = place->heightAboveHomeM,
        .heightAboveSeaM = valueAt(vehicle.motion, timestampUs, &MotionSample::altitudeAboveSeaM),
        .horizontalFovDeg = fovAt(vehicle, settings, timestampUs),
    };
    if (const auto axes = axesAt(vehicle, settings.mount, timestampUs))
        pose.directionDeg = directionOf(*axes);
    if (pose.heightAboveSeaM && !std::isfinite(*pose.heightAboveSeaM))
        pose.heightAboveSeaM.reset();
    return pose;
}

bool isZoomNotReported(const VehicleData &vehicle)
{
    constexpr double leastChangePercent = 1;
    constexpr std::int64_t reportsWithinUs = 3'000'000;
    const auto &zooms = vehicle.cameraZooms.samples();
    const auto isKnown = [](const CameraZoomSample &zoom) { return !std::isnan(zoom.percent); };
    const auto first = std::ranges::find_if(zooms, isKnown);
    // A percentage tells more than an accepted command: the command may have changed nothing.
    const auto change = first == zooms.end() ? zooms.begin() : std::find_if(first, zooms.end(), [&](const auto &zoom) {
        return isKnown(zoom) && std::abs(zoom.percent - first->percent) > leastChangePercent;
    });
    if (change == zooms.end() || vehicle.packets.samples().empty()
        || vehicle.packets.samples().back().timestampUs - change->timestampUs < reportsWithinUs)
        return false;
    const auto &fovs = vehicle.cameraFovs.samples();
    return std::ranges::all_of(fovs, [&fovs](const CameraFovSample &fov) {
        return fov.horizontalDeg == fovs.front().horizontalDeg;
    });
}

LocalFrame frameOf(const VehicleData &vehicle)
{
    if (vehicle.positions.samples().empty())
        return {};
    const PositionSample &first = vehicle.positions.samples().front();
    return LocalFrame({first.latitudeDeg, first.longitudeDeg});
}

CameraTrack cameraTrackOf(const VehicleData &vehicle, const CameraSettings &settings, const Ground &ground)
{
    return cameraTrackOf(vehicle, settings, ground, {.frame = frameOf(vehicle)});
}

CameraTrack cameraTrackOf(const VehicleData &vehicle, const CameraSettings &settings, const Ground &ground,
                          const TrackOrigin &origin)
{
    CameraTrack track;
    const std::optional<TimeRange> range = vehicle.timeRange();
    if (!range || vehicle.positions.samples().empty())
        return track;

    track.frame = origin.frame;
    track.onlyPhotos = settings.onlyPhotos;
    if (settings.onlyPhotos) {
        for (const PhotoSample &photo : vehicle.photos.samples()) {
            const Place place{.position = track.frame.toGround({photo.latitudeDeg, photo.longitudeDeg}),
                              .heightAboveHomeM = photo.altitudeAboveHomeM + origin.takeoffHeightM};
            if (!isInAir(place, ground))
                continue;
            if (const auto axes = axesAt(vehicle, settings.mount, photo.timestampUs))
                track.views.push_back(viewOf(vehicle, settings, place, *axes, photo.timestampUs));
            else
                ++track.photosWithoutAngle;
        }
        return track;
    }
    constexpr double stepS = double(kStepUs) / 1e6;
    for (std::int64_t timestampUs = range->startUs; timestampUs <= range->endUs; timestampUs += kStepUs) {
        if (!settings.isRecorded(timestampUs))
            continue;
        std::optional<Place> place = placeAt(vehicle, track.frame, timestampUs);
        if (!place) {
            track.withoutPositionS += stepS;
            continue;
        }
        place->heightAboveHomeM += origin.takeoffHeightM;
        if (!isInAir(*place, ground))
            continue;
        if (const auto axes = axesAt(vehicle, settings.mount, timestampUs))
            track.views.push_back(viewOf(vehicle, settings, *place, *axes, timestampUs));
        else
            track.withoutAngleS += stepS;
    }
    return track;
}

} // namespace groundseen
