// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"

#include <cstddef>
#include <vector>

namespace groundseen {

enum class TrackValue { Altitude, Speed, GpsError };

// Neighbouring track points with values of the same step. The next piece starts
// with the last point of this one, so the track has no breaks.
struct TrackPiece {
    std::size_t firstPoint = 0;
    std::size_t lastPoint = 0;
    int step = -1; // -1 when the value is unknown
};

struct TrackColoring {
    // Step i is from bounds[i] to bounds[i + 1]. The last bound may be infinite.
    std::vector<double> bounds;
    std::vector<TrackPiece> pieces;
};

// Divides the track into at most maxPieces pieces. In a long flight a piece may cover
// several values, then the highest one counts, and an unknown one counts before all.
[[nodiscard]] TrackColoring trackColoringOf(const VehicleData &vehicle, TrackValue value,
                                            std::size_t maxPieces = 500);

} // namespace groundseen
