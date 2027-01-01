// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/hint_places.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>

namespace groundseen {

namespace {

// The position and the camera angle of a drone put a place some metres off.
constexpr double kPlaceErrorM = 5;
constexpr double kWalkingMps = 1.5;
// Someone who was away for longer counts as a new hint, or everybody would become one person.
constexpr double kLongestWayM = 30;

double farthestM(std::int64_t passedUs)
{
    return std::min(kPlaceErrorM + kWalkingMps * double(passedUs) / 1e6, kLongestWayM);
}

double sizeOf(const PictureBox &box)
{
    return std::max(box.right - box.left, box.bottom - box.top);
}

using Cell = std::pair<std::int64_t, std::int64_t>;

// Joins the sightings of one person. wayBetween gives the way from one sighting to a later one, or
// nothing when it is too long. Such a way never goes farther than to the next cell, so in a long flight
// nobody is compared with everybody.
template<typename Any, typename Way, typename CellOf>
std::vector<std::vector<std::size_t>> joined(const std::vector<Any> &sightings, std::int64_t Any::*time, Way wayBetween,
                                             CellOf cellOf)
{
    std::vector<std::vector<std::size_t>> people;
    std::map<Cell, std::vector<std::size_t>> peopleIn; // by the last sighting
    for (std::size_t first = 0; first < sightings.size();) {
        std::size_t end = first;
        while (end < sightings.size() && sightings[end].*time == sightings[first].*time)
            ++end;

        // The closest pairs are joined first, each person and each finding only once.
        std::vector<std::tuple<double, std::size_t, std::size_t>> pairs;
        for (std::size_t i = first; i < end; ++i) {
            const auto [x, y] = cellOf(sightings[i]);
            for (const Cell &cell : {Cell{x - 1, y - 1}, {x - 1, y}, {x - 1, y + 1}, {x, y - 1}, {x, y}, {x, y + 1},
                                     {x + 1, y - 1}, {x + 1, y}, {x + 1, y + 1}}) {
                const auto near = peopleIn.find(cell);
                if (near == peopleIn.end())
                    continue;
                for (const std::size_t person : near->second) {
                    const std::optional<double> way = wayBetween(sightings[people[person].back()], sightings[i]);
                    if (way)
                        pairs.emplace_back(*way, person, i);
                }
            }
        }
        std::ranges::sort(pairs);
        std::set<std::size_t> peopleTaken;
        std::vector<bool> sightingTaken(end - first);
        for (const auto &[way, person, i] : pairs) {
            if (peopleTaken.contains(person) || sightingTaken[i - first])
                continue;
            peopleTaken.insert(person);
            sightingTaken[i - first] = true;
            std::erase(peopleIn[cellOf(sightings[people[person].back()])], person);
            peopleIn[cellOf(sightings[i])].push_back(person);
            people[person].push_back(i);
        }
        for (std::size_t i = first; i < end; ++i) {
            if (sightingTaken[i - first])
                continue;
            peopleIn[cellOf(sightings[i])].push_back(people.size());
            people.push_back({i});
        }
        first = end;
    }
    return people;
}

} // namespace

std::vector<HintPlace> placesOf(const std::vector<Sighting> &sightings)
{
    const auto wayBetween = [](const Sighting &last, const Sighting &next) -> std::optional<double> {
        const double wayM = std::hypot(next.place.eastM - last.place.eastM, next.place.northM - last.place.northM);
        return wayM <= farthestM(next.timestampUs - last.timestampUs) ? std::optional(wayM) : std::nullopt;
    };
    const auto cellOf = [](const Sighting &sighting) {
        const auto indexOf = [](double offsetM) { return std::int64_t(std::floor(offsetM / kLongestWayM)); };
        return Cell{indexOf(sighting.place.eastM), indexOf(sighting.place.northM)};
    };
    std::vector<HintPlace> hints;
    for (std::vector<std::size_t> &person : joined(sightings, &Sighting::timestampUs, wayBetween, cellOf)) {
        const std::size_t best = std::ranges::max(person, {}, [&sightings](std::size_t i) {
            return sightings[i].finding.confidence;
        });
        hints.push_back({.range = {sightings[person.front()].timestampUs, sightings[person.back()].timestampUs},
                         .sightingCount = int(person.size()),
                         .best = sightings[best],
                         .sightings = std::move(person)});
    }
    std::ranges::stable_sort(hints, std::greater{}, [](const HintPlace &hint) { return hint.best.finding.confidence; });
    return hints;
}

std::vector<std::vector<std::size_t>> peopleOnStrip(const std::vector<StripSighting> &sightings)
{
    // Measured in open videos: farther than two sizes away there was always something else, however much
    // time had passed.
    constexpr double farthestSizes = 1.5;
    constexpr double placeError = 0.01;
    constexpr std::int64_t longestPauseUs = 10'000'000;
    return joined(sightings, &StripSighting::timeUs,
                  [](const StripSighting &last, const StripSighting &next) -> std::optional<double> {
                      const double way = std::hypot(next.box.left + next.box.right - last.box.left - last.box.right,
                                                    next.box.top + next.box.bottom - last.box.top - last.box.bottom) / 2;
                      const double size = std::max(sizeOf(last.box), sizeOf(next.box));
                      const double reach = std::max(placeError, farthestSizes * size);
                      return next.timeUs - last.timeUs <= longestPauseUs && way <= reach ? std::optional(way) : std::nullopt;
                  },
                  [](const StripSighting &sighting) { return Cell{sighting.timeUs / longestPauseUs, 0}; });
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
