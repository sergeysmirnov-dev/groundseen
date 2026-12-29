// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/time_range.h"
#include "coverage/camera_view.h"
#include "hints/picture_tiles.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace groundseen {

// One finding in one picture and the place on the ground where it stands.
struct Sighting {
    std::int64_t timestampUs = 0;
    Finding finding;
    GroundPoint place;
};

// A place where there may be a person. The operator looks at one place, not at every picture of it.
struct HintPlace {
    TimeRange range;
    int sightingCount = 0;
    Sighting best; // the surest one
    std::vector<std::size_t> sightings; // their numbers in the list, in the order of time
};

// Puts together the sightings of one person, who may walk. Two findings in the same picture are
// always two places. The sightings must be sorted by time. The surest places come first.
[[nodiscard]] std::vector<HintPlace> placesOf(const std::vector<Sighting> &sightings);

// One finding in a video whose camera direction is unknown. The pictures lie on one long strip, each
// where the picture before shows the same ground. The box is on this strip, its unit is the width of a
// picture.
struct StripSighting {
    std::int64_t timeUs = 0;
    PictureBox box;
};

// The same for the strip: numbers of the sightings of one person, in the order of time. The next
// sighting has to be next to the last one, measured by the size of the person. The sightings must be sorted by time.
[[nodiscard]] std::vector<std::vector<std::size_t>> peopleOnStrip(const std::vector<StripSighting> &sightings);

// How long a standing person is in the picture. From above only the shoulders are seen. When this
// is less than the model needs, no hint does not mean anything.
[[nodiscard]] double personLengthPx(const GroundLook &look);
// The same at the best part of the picture: near its edges the camera sees people more from the side.
// Empty when the ground is not in the picture.
[[nodiscard]] std::optional<double> longestPersonPx(const CameraView &view, const Ground &ground = {});

} // namespace groundseen
