// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace groundseen {

using JoinCell = std::pair<std::int64_t, std::int64_t>;

// Joins the places of one person, picture after picture. The rules give the way between two places, or
// nothing when it is too long for the time between them. Such a way never goes farther than to the next
// cell, so in a long flight nobody is compared with everybody.
template <typename Place, typename Rules>
class PeopleJoiner
{
public:
    // The number of the person for every place. Two places of one picture are always two people.
    std::vector<std::size_t> add(std::int64_t timeUs, std::span<const Place> places)
    {
        // The closest pairs are joined first, each person and each place only once.
        std::vector<std::tuple<double, std::size_t, std::size_t>> pairs;
        for (std::size_t i = 0; i < places.size(); ++i) {
            for (const std::size_t person : peopleNear(Rules::cellOf(places[i], timeUs))) {
                if (const std::optional<double> way = wayTo(m_people[person], timeUs, places[i]))
                    pairs.emplace_back(*way, person, i);
            }
        }
        std::ranges::sort(pairs);
        std::vector<std::optional<std::size_t>> people(places.size());
        std::set<std::size_t> taken;
        for (const auto &[way, person, i] : pairs) {
            if (!people[i] && taken.insert(person).second)
                people[i] = person;
        }

        std::vector<std::size_t> numbers;
        for (std::size_t i = 0; i < places.size(); ++i) {
            if (!people[i]) {
                people[i] = m_people.size();
                m_people.emplace_back();
            }
            std::vector<Seen> &seen = m_people[*people[i]];
            seen.insert(std::ranges::upper_bound(seen, timeUs, {}, &Seen::timeUs), {timeUs, places[i]});
            m_peopleIn[Rules::cellOf(places[i], timeUs)].insert(*people[i]);
            numbers.push_back(*people[i]);
        }
        return numbers;
    }

private:
    struct Seen {
        std::int64_t timeUs = 0;
        Place place;
    };

    std::set<std::size_t> peopleNear(const JoinCell &cell) const
    {
        std::set<std::size_t> people;
        for (std::int64_t x = cell.first - 1; x <= cell.first + 1; ++x) {
            for (std::int64_t y = cell.second - 1; y <= cell.second + 1; ++y) {
                if (const auto near = m_peopleIn.find({x, y}); near != m_peopleIn.end())
                    people.insert(near->second.begin(), near->second.end());
            }
        }
        return people;
    }

    // From where the person was seen closest to this time, before or after it.
    static std::optional<double> wayTo(const std::vector<Seen> &person, std::int64_t timeUs, const Place &place)
    {
        const auto after = std::ranges::lower_bound(person, timeUs, {}, &Seen::timeUs);
        if (after != person.end() && after->timeUs == timeUs)
            return std::nullopt;
        const bool useAfter = after == person.begin()
            || (after != person.end() && after->timeUs - timeUs < timeUs - std::prev(after)->timeUs);
        const Seen &closest = useAfter ? *after : *std::prev(after);
        return Rules::wayBetween(closest.place, place, useAfter ? closest.timeUs - timeUs : timeUs - closest.timeUs);
    }

    std::vector<std::vector<Seen>> m_people; // each in the order of time
    std::map<JoinCell, std::set<std::size_t>> m_peopleIn;
};

} // namespace groundseen
