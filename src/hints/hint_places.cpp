// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/hint_places.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <tuple>

namespace groundseen {

namespace {

// The position and the camera angle of a drone put a place some metres off.
constexpr double kPlaceErrorM = 5;
constexpr double kWalkingMps = 1.5;
// Someone who was away for longer counts as a new hint, or everybody would become one person.
constexpr double kLongestWayM = 30;

struct OpenPlace {
    HintPlace hint;
    Sighting last;
};

double farthestM(std::int64_t passedUs)
{
    return std::min(kPlaceErrorM + kWalkingMps * double(passedUs) / 1e6, kLongestWayM);
}

} // namespace

std::vector<HintPlace> placesOf(const std::vector<Sighting> &sightings)
{
    std::vector<OpenPlace> places;
    for (std::size_t first = 0; first < sightings.size();) {
        const std::int64_t timestampUs = sightings[first].timestampUs;
        std::size_t end = first;
        while (end < sightings.size() && sightings[end].timestampUs == timestampUs)
            ++end;

        // The closest pairs are joined first, each place and each finding only once.
        std::vector<std::tuple<double, std::size_t, std::size_t>> pairs;
        for (std::size_t place = 0; place < places.size(); ++place) {
            const Sighting &last = places[place].last;
            for (std::size_t i = first; i < end; ++i) {
                const double wayM = std::hypot(sightings[i].place.eastM - last.place.eastM,
                                               sightings[i].place.northM - last.place.northM);
                if (wayM <= farthestM(timestampUs - last.timestampUs))
                    pairs.emplace_back(wayM, place, i);
            }
        }
        std::ranges::sort(pairs);
        std::vector<bool> placeTaken(places.size());
        std::vector<bool> sightingTaken(end - first);
        for (const auto &[wayM, place, i] : pairs) {
            if (placeTaken[place] || sightingTaken[i - first])
                continue;
            placeTaken[place] = true;
            sightingTaken[i - first] = true;
            HintPlace &hint = places[place].hint;
            hint.range.endUs = timestampUs;
            ++hint.sightingCount;
            hint.sightings.push_back(i);
            if (sightings[i].finding.confidence > hint.best.finding.confidence)
                hint.best = sightings[i];
            places[place].last = sightings[i];
        }
        for (std::size_t i = first; i < end; ++i) {
            if (!sightingTaken[i - first]) {
                places.push_back({.hint = {.range = {timestampUs, timestampUs}, .sightingCount = 1, .best = sightings[i],
                                           .sightings = {i}},
                                  .last = sightings[i]});
            }
        }
        first = end;
    }

    std::vector<HintPlace> hints;
    for (const OpenPlace &place : places)
        hints.push_back(place.hint);
    std::ranges::stable_sort(hints, std::greater{}, [](const HintPlace &hint) { return hint.best.finding.confidence; });
    return hints;
}

double personLengthPx(const GroundLook &look)
{
    constexpr double shouldersM = 0.5;
    constexpr double heightM = 1.7;
    const double angle = look.angleDeg * std::numbers::pi / 180;
    // On the ground a pixel is stretched away from the camera. A person stands across the ray.
    const double pixelM = look.cmPerPixel / 100 * std::cos(angle);
    return pixelM > 0 ? (shouldersM * std::cos(angle) + heightM * std::sin(angle)) / pixelM : 0;
}

std::optional<double> longestPersonPx(const CameraView &view, const Ground &ground)
{
    std::optional<double> longestPx;
    for (const PicturePlace &part : {PicturePlace{0.5, 0.5}, {0.5, 0.05}, {0.5, 0.95}, {0.05, 0.5}, {0.95, 0.5}}) {
        const auto place = groundOf(view, part, ground);
        const auto look = place ? lookAt(view, *place, ground) : std::nullopt;
        if (look)
            longestPx = std::max(longestPx.value_or(0), personLengthPx(*look));
    }
    return longestPx;
}

} // namespace groundseen
