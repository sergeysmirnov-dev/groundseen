// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/look_times.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace groundseen {

namespace {

constexpr std::int64_t kTryEveryUs = 100'000;
constexpr std::int64_t kShortestUs = 200'000;
constexpr std::int64_t kLongestUs = 1'000'000;
constexpr double kLargestShift = 1.0 / 3; // between two looks, as a part of the picture

// How far the ground has moved in the picture. The places are near the middle, so that they stay in the
// picture for a while whatever the camera does.
double shiftOf(const CameraView &before, const CameraView &after, const Ground &ground)
{
    double shift = 0;
    for (const double right : {0.35, 0.5, 0.65}) {
        for (const double down : {0.35, 0.5, 0.65}) {
            const auto place = groundOf(before, {right, down}, ground);
            if (!place)
                continue; // the sky
            const auto now = pictureOf(after, *place, ground);
            if (!now)
                return std::numeric_limits<double>::infinity();
            shift = std::max({shift, std::abs(now->right - right), std::abs(now->down - down)});
        }
    }
    return shift;
}

} // namespace

std::vector<std::int64_t> lookTimes(std::int64_t fromUs, std::int64_t untilUs, const VideoViewAt &viewAt,
                                    const Ground &ground)
{
    std::vector<std::int64_t> times;
    std::optional<CameraView> last;
    for (std::int64_t timeUs = fromUs; timeUs < untilUs; timeUs += kTryEveryUs) {
        if (!times.empty()) {
            const std::int64_t passedUs = timeUs - times.back();
            if (passedUs < kShortestUs)
                continue;
            if (passedUs < kLongestUs) {
                // Too late one try further means now.
                const auto next = last ? viewAt(timeUs + kTryEveryUs) : std::nullopt;
                if (!next || shiftOf(*last, *next, ground) <= kLargestShift)
                    continue;
            }
        }
        times.push_back(timeUs);
        last = viewAt(timeUs);
    }
    return times;
}

} // namespace groundseen
