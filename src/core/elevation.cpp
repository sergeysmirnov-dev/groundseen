// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/elevation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace groundseen {

namespace {

constexpr std::array kPointsPerSide{1201, 3601}; // about 90 and 30 metres between points
constexpr std::int16_t kHole = -32768;

} // namespace

ElevationSquare squareOf(const GeoPoint &place)
{
    return {.southDeg = int(std::floor(place.latitudeDeg)), .westDeg = int(std::floor(place.longitudeDeg))};
}

std::string elevationFileName(const ElevationSquare &square)
{
    std::array<char, 32> name{};
    std::snprintf(name.data(), name.size(), "%c%02d%c%03d.hgt", square.southDeg < 0 ? 'S' : 'N',
                  std::abs(square.southDeg), square.westDeg < 0 ? 'W' : 'E', std::abs(square.westDeg));
    return name.data();
}

std::optional<ElevationTile> ElevationTile::parse(const ElevationSquare &square, std::span<const std::uint8_t> file)
{
    const auto side = std::ranges::find_if(
        kPointsPerSide, [&file](int points) { return file.size() == std::size_t(points) * std::size_t(points) * 2; });
    if (side == kPointsPerSide.end())
        return std::nullopt;

    ElevationTile tile;
    tile.m_square = square;
    tile.m_pointsPerSide = *side;
    tile.m_heightsM.reserve(file.size() / 2);
    for (std::size_t i = 0; i < file.size(); i += 2)
        tile.m_heightsM.push_back(std::int16_t(std::uint16_t(file[i] << 8 | file[i + 1])));
    return tile;
}

std::optional<double> ElevationTile::heightM(const GeoPoint &place) const
{
    const double steps = m_pointsPerSide - 1;
    const double column = (place.longitudeDeg - m_square.westDeg) * steps;
    const double row = (m_square.southDeg + 1 - place.latitudeDeg) * steps;
    if (!(column >= 0) || !(row >= 0) || column > steps || row > steps)
        return std::nullopt;

    const int west = std::min(int(column), m_pointsPerSide - 2);
    const int north = std::min(int(row), m_pointsPerSide - 2);
    const double east = column - west;
    const double south = row - north;
    const auto at = [this](int r, int c) {
        return m_heightsM[std::size_t(r) * std::size_t(m_pointsPerSide) + std::size_t(c)];
    };
    const std::array corners{at(north, west), at(north, west + 1), at(north + 1, west), at(north + 1, west + 1)};
    if (std::ranges::find(corners, kHole) != corners.end())
        return std::nullopt;
    return std::lerp(std::lerp(double(corners[0]), double(corners[1]), east),
                     std::lerp(double(corners[2]), double(corners[3]), east), south);
}

MapPoint heightPointOf(const GeoPoint &place)
{
    constexpr double side = double(kHeightPictureSide) * (1 << kHeightPictureZoom);
    const double latitude = place.latitudeDeg * std::numbers::pi / 180;
    // A height belongs to the north-western corner of its point, not to the middle: measured against
    // the Copernicus heights.
    return {.column = (place.longitudeDeg + 180) / 360 * side,
            .row = (1 - std::asinh(std::tan(latitude)) / std::numbers::pi) / 2 * side};
}

} // namespace groundseen
