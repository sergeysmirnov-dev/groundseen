// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "core/time_range.h"
#include "hints/people_joiner.h"
#include "hints/picture_tiles.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace groundseen {

// One finding in one picture.
struct Sighting {
    // Empty when it is not known where the camera looked.
    std::optional<GroundPoint> place;
    // On the long strip that the pictures of a video make when each lies where the picture before shows
    // the same ground. The unit is the width of a picture.
    PictureBox onStrip;
};

// Keeps who is who while the search goes on. A person that is seen in many pictures is one hint, and
// hints that are close together are one group. Pictures may come in any order: after a live flight the
// ones that were left out are searched. What was put together once never changes, it only grows, so
// nothing moves on the screen while the operator works with it. The numbers stay the same too.
class HintBook
{
public:
    struct Numbers {
        std::size_t track = 0; // one person as the pictures of one video show it
        std::size_t hint = 0;
    };
    struct Hint {
        TimeRange range;
        std::optional<GroundPoint> place; // of the first sighting
        std::size_t group = 0;
    };
    struct Group {
        std::int64_t startUs = 0; // of the first hint
        std::vector<std::size_t> hints; // the oldest number first
    };

    // Findings of one picture. The video is any number that tells the videos apart.
    std::vector<Numbers> add(std::size_t video, std::int64_t timestampUs, std::span<const Sighting> sightings);

    const std::vector<Hint> &hints() const { return m_hints; }
    const std::vector<Group> &groups() const { return m_groups; }

private:
    struct OnGround {
        static std::optional<double> wayBetween(const GroundPoint &a, const GroundPoint &b, std::int64_t passedUs);
        static JoinCell cellOf(const GroundPoint &place, std::int64_t timestampUs);
    };
    struct OnStrip {
        static std::optional<double> wayBetween(const PictureBox &a, const PictureBox &b, std::int64_t passedUs);
        static JoinCell cellOf(const PictureBox &box, std::int64_t timestampUs);
    };
    struct Track {
        std::size_t number = 0;
        std::optional<std::size_t> hint; // of its last sighting
    };

    std::size_t addHint(std::int64_t timestampUs, const std::optional<GroundPoint> &place);
    std::size_t groupFor(std::int64_t timestampUs, const std::optional<GroundPoint> &place);

    PeopleJoiner<GroundPoint, OnGround> m_onGround;
    std::vector<std::size_t> m_hintOnGround; // for every person on the ground
    std::map<std::size_t, PeopleJoiner<PictureBox, OnStrip>> m_onStrips;
    std::map<std::size_t, std::vector<Track>> m_tracks; // by the video
    std::size_t m_trackCount = 0;
    std::vector<Hint> m_hints;
    std::vector<Group> m_groups;
};

} // namespace groundseen
