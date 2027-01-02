// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/hint_book.h"

#include <algorithm>
#include <cmath>

namespace groundseen {

namespace {

// The position and the camera angle of a drone put a place some metres off.
constexpr double kPlaceErrorM = 5;
constexpr double kWalkingMps = 1.5;
// Someone who was away for longer counts as a new hint, or everybody would become one person.
constexpr double kLongestWayM = 30;

constexpr std::int64_t kLongestStripPauseUs = 10'000'000;

// Measured from the first hint of a group, or a long beach would become one group.
constexpr double kGroupRadiusM = 25;
// Without a place only the time is left.
constexpr std::int64_t kSameLookUs = 10'000'000;
// The operator looks at all pictures of a group together.
constexpr std::size_t kLargestGroup = 40;

double wayM(const GroundPoint &a, const GroundPoint &b)
{
    return std::hypot(a.eastM - b.eastM, a.northM - b.northM);
}

double sizeOf(const PictureBox &box)
{
    return std::max(box.right - box.left, box.bottom - box.top);
}

void include(TimeRange &range, std::int64_t timestampUs)
{
    range.startUs = std::min(range.startUs, timestampUs);
    range.endUs = std::max(range.endUs, timestampUs);
}

} // namespace

std::optional<double> HintBook::OnGround::wayBetween(const GroundPoint &a, const GroundPoint &b, std::int64_t passedUs)
{
    const double way = wayM(a, b);
    const double farthest = std::min(kPlaceErrorM + kWalkingMps * double(passedUs) / 1e6, kLongestWayM);
    return way <= farthest ? std::optional(way) : std::nullopt;
}

JoinCell HintBook::OnGround::cellOf(const GroundPoint &place, std::int64_t)
{
    const auto indexOf = [](double offsetM) { return std::int64_t(std::floor(offsetM / kLongestWayM)); };
    return {indexOf(place.eastM), indexOf(place.northM)};
}

std::optional<double> HintBook::OnStrip::wayBetween(const PictureBox &a, const PictureBox &b, std::int64_t passedUs)
{
    // Measured in open videos: farther than two sizes away there was always something else, however much
    // time had passed.
    constexpr double farthestSizes = 1.5;
    constexpr double placeError = 0.01;
    const double way = std::hypot(b.left + b.right - a.left - a.right, b.top + b.bottom - a.top - a.bottom) / 2;
    const double reach = std::max(placeError, farthestSizes * std::max(sizeOf(a), sizeOf(b)));
    return passedUs <= kLongestStripPauseUs && way <= reach ? std::optional(way) : std::nullopt;
}

JoinCell HintBook::OnStrip::cellOf(const PictureBox &, std::int64_t timestampUs)
{
    return {timestampUs / kLongestStripPauseUs, 0};
}

std::vector<HintBook::Numbers> HintBook::add(std::size_t video, std::int64_t timestampUs,
                                             std::span<const Sighting> sightings)
{
    std::vector<PictureBox> boxes;
    std::vector<GroundPoint> places;
    for (const Sighting &sighting : sightings) {
        boxes.push_back(sighting.onStrip);
        if (sighting.place)
            places.push_back(*sighting.place);
    }
    const std::vector<std::size_t> onStrip = m_onStrips[video].add(timestampUs, boxes);
    const std::vector<std::size_t> onGround = m_onGround.add(timestampUs, places);

    std::vector<Track> &tracks = m_tracks[video];
    std::vector<Numbers> numbers;
    for (std::size_t i = 0, placed = 0; i < sightings.size(); ++i) {
        if (onStrip[i] == tracks.size())
            tracks.push_back({.number = m_trackCount++});
        Track &track = tracks[onStrip[i]];
        std::size_t hint = 0;
        if (sightings[i].place) {
            const std::size_t person = onGround[placed++];
            if (person == m_hintOnGround.size())
                m_hintOnGround.push_back(addHint(timestampUs, sightings[i].place));
            hint = m_hintOnGround[person];
        } else {
            hint = track.hint ? *track.hint : addHint(timestampUs, std::nullopt);
        }
        track.hint = hint;
        include(m_hints[hint].range, timestampUs);
        numbers.push_back({.track = track.number, .hint = hint});
    }
    return numbers;
}

std::size_t HintBook::addHint(std::int64_t timestampUs, const std::optional<GroundPoint> &place)
{
    const std::size_t number = m_hints.size();
    const std::size_t group = groupFor(timestampUs, place);
    m_groups[group].hints.push_back(number);
    m_hints.push_back({.range = {timestampUs, timestampUs}, .place = place, .group = group});
    return number;
}

std::size_t HintBook::groupFor(std::int64_t timestampUs, const std::optional<GroundPoint> &place)
{
    std::optional<std::size_t> closest;
    double closestM = kGroupRadiusM;
    for (std::size_t number = 0; number < m_groups.size(); ++number) {
        const Group &group = m_groups[number];
        const Hint &first = m_hints[group.hints.front()];
        if (first.place.has_value() != place.has_value() || group.hints.size() >= kLargestGroup
            || (!place && std::abs(timestampUs - group.startUs) > kSameLookUs))
            continue;
        const double way = place ? wayM(*place, *first.place) : 0;
        if (way <= closestM) {
            closest = number;
            closestM = way;
        }
    }
    if (closest)
        return *closest;
    m_groups.push_back({.startUs = timestampUs});
    return m_groups.size() - 1;
}

} // namespace groundseen
