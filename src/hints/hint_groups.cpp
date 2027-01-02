// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/hint_groups.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace groundseen {

namespace {

constexpr std::size_t kSmallestGroup = 4;
// Measured from the first hint of a group, or a long beach would become one group.
constexpr double kGroupRadiusM = 25;
constexpr std::int64_t kLongestPauseUs = 30'000'000;
// Without a place only the time is left.
constexpr std::int64_t kSameLookUs = 10'000'000;

struct Group {
    std::vector<std::size_t> spots;
    HintSpot first;
    std::int64_t endUs = 0;
};

bool isOver(const Group &group, std::int64_t nowUs)
{
    return group.first.place ? nowUs > group.endUs + kLongestPauseUs : nowUs > group.first.range.startUs + kSameLookUs;
}

} // namespace

std::vector<std::vector<std::size_t>> groupsOf(const std::vector<HintSpot> &spots)
{
    std::vector<Group> groups;
    std::vector<std::size_t> open; // groups that may still grow
    for (std::size_t i = 0; i < spots.size(); ++i) {
        const HintSpot &spot = spots[i];
        std::erase_if(open, [&](std::size_t group) { return isOver(groups[group], spot.range.startUs); });
        Group *closest = nullptr;
        double closestM = kGroupRadiusM;
        for (const std::size_t number : open) {
            const std::optional<GroundPoint> &center = groups[number].first.place;
            if (center.has_value() != spot.place.has_value())
                continue;
            const double wayM = center ? std::hypot(spot.place->eastM - center->eastM, spot.place->northM - center->northM) : 0;
            if (wayM <= closestM) {
                closest = &groups[number];
                closestM = wayM;
            }
        }
        if (!closest) {
            open.push_back(groups.size());
            closest = &groups.emplace_back(Group{.first = spot});
        }
        closest->spots.push_back(i);
        closest->endUs = std::max(closest->endUs, spot.range.endUs);
    }

    std::vector<std::vector<std::size_t>> result;
    for (Group &group : groups) {
        if (group.spots.size() >= kSmallestGroup) {
            result.push_back(std::move(group.spots));
            continue;
        }
        for (const std::size_t spot : group.spots)
            result.push_back({spot});
    }
    std::ranges::sort(result, {}, [](const std::vector<std::size_t> &group) { return group.front(); });
    return result;
}

} // namespace groundseen
