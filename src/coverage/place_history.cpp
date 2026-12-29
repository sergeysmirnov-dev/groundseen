// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coverage/place_history.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <limits>

namespace groundseen {

namespace {

constexpr std::int64_t kMaxPauseUs = 1'000'000;
constexpr double kFromAboveDeg = 20;
constexpr std::size_t kFromAbove = 8;

std::size_t directionOf(const GroundLook &look)
{
    if (look.angleDeg <= kFromAboveDeg)
        return kFromAbove;
    return std::size_t(std::lround(look.directionDeg / 45)) % 8;
}

struct TimedLook {
    std::int64_t timestampUs = 0;
    GroundLook look;
};

PlaceMoment momentOf(std::span<const TimedLook> looks)
{
    double finest = std::numeric_limits<double>::infinity();
    for (const TimedLook &item : looks)
        finest = std::min(finest, item.look.cmPerPixel);

    // While the drone passes over, the detail hardly changes. Of almost equal frames take
    // the one closest to the view from above, not a random one.
    const TimedLook *best = nullptr;
    for (const TimedLook &item : looks) {
        if (item.look.cmPerPixel <= finest * 1.02 && (!best || item.look.angleDeg < best->look.angleDeg))
            best = &item;
    }
    return {.range = {looks.front().timestampUs, looks.back().timestampUs},
            .bestUs = best->timestampUs,
            .best = best->look};
}

} // namespace

PlaceHistory historyOf(std::span<const CameraTrack> tracks, const GroundPoint &place, double requiredCmPerPixel,
                       const Ground &ground)
{
    PlaceHistory history;
    std::bitset<9> directions;
    std::vector<TimedLook> looks;
    for (std::size_t track = 0; track < tracks.size(); ++track) {
        const std::int64_t maxPauseUs = tracks[track].onlyPhotos ? 0 : kMaxPauseUs;
        const auto finishMoment = [&] {
            if (!looks.empty()) {
                history.moments.push_back(momentOf(looks));
                history.moments.back().track = track;
            }
            looks.clear();
        };
        for (const CameraView &view : tracks[track].views) {
            const std::optional<GroundLook> look = lookAt(view, place, ground);
            if (!look)
                continue;
            if (!looks.empty() && view.timestampUs - looks.back().timestampUs > maxPauseUs)
                finishMoment();
            looks.push_back({view.timestampUs, *look});
            if (look->cmPerPixel <= requiredCmPerPixel)
                directions.set(directionOf(*look));
        }
        finishMoment();
    }
    std::ranges::stable_sort(history.moments, {},
                             [](const PlaceMoment &moment) { return moment.best.cmPerPixel; });
    history.directionCount = int(directions.count());
    return history;
}

} // namespace groundseen
