// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace groundseen {

// A square of one degree, named after its south-western corner.
struct ElevationSquare {
    int southDeg = 0;
    int westDeg = 0;

    bool operator==(const ElevationSquare &) const = default;
};

[[nodiscard]] ElevationSquare squareOf(const GeoPoint &place);

// The usual name of the file with the heights of a square, for example N44E020.hgt.
[[nodiscard]] std::string elevationFileName(const ElevationSquare &square);

// Ground heights in the format of the SRTM mission: rows of points from north to south, two
// bytes each. Neighbouring files share their border points.
class ElevationTile
{
public:
    // Empty when the size of the file is not one of the two known ones.
    [[nodiscard]] static std::optional<ElevationTile> parse(const ElevationSquare &square,
                                                            std::span<const std::uint8_t> file);

    // Above the sea. Empty outside the square and where the file has a hole.
    [[nodiscard]] std::optional<double> heightM(const GeoPoint &place) const;

private:
    ElevationSquare m_square;
    int m_pointsPerSide = 0;
    std::vector<std::int16_t> m_heightsM;
};

// The other known form of heights are the squares of a web map, as pictures: the color of a point is its
// height. One zoom is enough, about 27 m between points in the middle of Europe.
inline constexpr int kHeightPictureZoom = 12;
inline constexpr int kHeightPictureSide = 256;

// On the whole web map of this zoom, counted in points from the north-western corner.
struct MapPoint {
    double column = 0;
    double row = 0;
};
[[nodiscard]] MapPoint heightPointOf(const GeoPoint &place);

// The "terrarium" encoding of the heights.
[[nodiscard]] constexpr double heightOfColorM(int red, int green, int blue)
{
    return red * 256.0 + green + blue / 256.0 - 32'768;
}

} // namespace groundseen
