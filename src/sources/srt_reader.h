// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace groundseen {

// The telemetry that DJI drones write as subtitles into a file next to the video.
struct SrtEntry {
    std::int64_t videoTimeUs = 0; // from the first picture
    double latitudeDeg = 0;
    double longitudeDeg = 0;
    std::optional<double> heightAboveTakeoffM;
    std::optional<double> heightAboveSeaM;
};

struct SrtContent {
    std::vector<SrtEntry> entries; // in the order of time
    // The first date in the text, such as "2024-01-15 14:30:22.123", and its moment in the video.
    // The drone does not write its time zone.
    std::string clockText;
    std::int64_t clockVideoTimeUs = 0;
};

// Reads the form with names in brackets: [latitude: 59.3] [longitude: 18.2] [rel_alt: 1.3 abs_alt: 132.8].
// The older GPS(…) form is left out: models disagree about the order of its numbers.
[[nodiscard]] SrtContent readSrt(std::string_view text);

// The same data as from a telemetry log. The file has no heading, so it is the direction of flight.
[[nodiscard]] VehicleData vehicleOf(const std::vector<SrtEntry> &entries, std::int64_t videoStartUs);

} // namespace groundseen
