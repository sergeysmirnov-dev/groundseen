// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "analysis/track_coloring.h"

#include "core/link_quality.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace groundseen {

namespace {

constexpr int kMaxSteps = 5;

template <typename Sample>
const Sample *sampleAt(const TimeSeries<Sample> &series, std::int64_t timestampUs)
{
    // Different data starts at slightly different moments.
    constexpr std::int64_t kStartDelayUs = 1'000'000;
    const Sample *sample = series.latestAt(timestampUs);
    if (!sample) {
        sample = series.nextAfter(timestampUs);
        return sample && sample->timestampUs - timestampUs <= kStartDelayUs ? sample : nullptr;
    }
    return timestampUs - sample->timestampUs <= kLinkTimeoutUs ? sample : nullptr;
}

std::optional<double> valueAt(const VehicleData &vehicle, TrackValue value, std::int64_t timestampUs)
{
    if (value == TrackValue::GpsError) {
        const GpsSample *gps = sampleAt(vehicle.gps, timestampUs);
        return gps && gps->hasFix ? gps->horizontalErrorM : std::nullopt;
    }
    const MotionSample *motion = sampleAt(vehicle.motion, timestampUs);
    if (!motion)
        return std::nullopt;
    return value == TrackValue::Altitude ? motion->altitudeAboveHomeM : motion->groundSpeedMps;
}

// Round numbers: 1, 2, 2.5 or 5, multiplied by a power of ten.
std::vector<double> roundBounds(double lowest, double highest)
{
    for (double power = 1;; power *= 10) {
        for (const double factor : {1.0, 2.0, 2.5, 5.0}) {
            const double width = factor * power;
            const double first = std::floor(lowest / width);
            const double last = std::max(std::ceil(highest / width), first + 1);
            if (last - first > kMaxSteps)
                continue;
            std::vector<double> bounds;
            for (double i = first; i <= last; ++i)
                bounds.push_back(i * width);
            return bounds;
        }
    }
}

int stepOf(double value, const std::vector<double> &bounds)
{
    const auto next = std::upper_bound(bounds.begin(), bounds.end(), value);
    // The highest value may lie exactly on the last bound.
    return std::clamp(int(next - bounds.begin()) - 1, 0, int(bounds.size()) - 2);
}

} // namespace

TrackColoring trackColoringOf(const VehicleData &vehicle, TrackValue value, std::size_t maxPieces)
{
    const std::vector<PositionSample> &points = vehicle.positions.samples();
    if (points.size() < 2 || maxPieces == 0)
        return {};

    // One value for every line between two points.
    std::vector<std::optional<double>> values;
    values.reserve(points.size() - 1);
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -lowest;
    for (std::size_t i = 1; i < points.size(); ++i) {
        std::optional<double> current;
        if (points[i].timestampUs - points[i - 1].timestampUs <= kLinkTimeoutUs)
            current = valueAt(vehicle, value, points[i].timestampUs);
        if (current) {
            lowest = std::min(lowest, *current);
            highest = std::max(highest, *current);
        }
        values.push_back(current);
    }

    TrackColoring coloring;
    // The same steps for the GPS error in every flight, so that flights can be compared.
    if (value == TrackValue::GpsError)
        coloring.bounds = {0, 1, 2, 5, 10, std::numeric_limits<double>::infinity()};
    else if (lowest <= highest)
        coloring.bounds = roundBounds(lowest, highest);

    const std::size_t linesPerPiece = (values.size() + maxPieces - 1) / maxPieces;
    for (std::size_t first = 0; first < values.size(); first += linesPerPiece) {
        const std::size_t end = std::min(first + linesPerPiece, values.size());
        int step = 0;
        for (std::size_t i = first; i < end && step >= 0; ++i)
            step = values[i] ? std::max(step, stepOf(*values[i], coloring.bounds)) : -1;
        if (!coloring.pieces.empty() && coloring.pieces.back().step == step)
            coloring.pieces.back().lastPoint = end;
        else
            coloring.pieces.push_back({.firstPoint = first, .lastPoint = end, .step = step});
    }
    return coloring;
}

} // namespace groundseen
