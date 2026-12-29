// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/picture_tiles.h"

#include <algorithm>
#include <cstdint>
#include <functional>

namespace groundseen {

namespace {

// Starts of the tiles along one side. The last one ends at the edge, the others are spread evenly.
std::vector<int> startsOf(int lengthPx, int tilePx, int overlapPx)
{
    if (lengthPx <= tilePx)
        return {0};
    const int stepPx = std::max(tilePx - overlapPx, 1);
    const int count = (lengthPx - tilePx + stepPx - 1) / stepPx + 1;
    std::vector<int> starts;
    for (int i = 0; i < count; ++i)
        starts.push_back(int(std::int64_t(lengthPx - tilePx) * i / (count - 1)));
    return starts;
}

double areaOf(const PictureBox &box)
{
    return std::max(box.right - box.left, 0.0) * std::max(box.bottom - box.top, 0.0);
}

} // namespace

std::vector<PictureBox> tilesOf(int widthPx, int heightPx, int tilePx, int overlapPx)
{
    std::vector<PictureBox> tiles;
    if (widthPx <= 0 || heightPx <= 0 || tilePx <= 0)
        return tiles;
    for (const int top : startsOf(heightPx, tilePx, overlapPx)) {
        for (const int left : startsOf(widthPx, tilePx, overlapPx))
            tiles.push_back({double(left), double(top), double(left + tilePx), double(top + tilePx)});
    }
    return tiles;
}

bool isStripAtSeam(const PictureBox &box, const PictureBox &tile, int widthPx, int heightPx)
{
    constexpr double thinnestPerson = 4; // times longer than wide
    const double nearPx = (tile.right - tile.left) / 100;
    const double width = box.right - box.left;
    const double height = box.bottom - box.top;
    if (height > width * thinnestPerson) {
        return (tile.left > 0 && box.left < tile.left + nearPx)
            || (tile.right < widthPx && box.right > tile.right - nearPx);
    }
    if (width > height * thinnestPerson) {
        return (tile.top > 0 && box.top < tile.top + nearPx)
            || (tile.bottom < heightPx && box.bottom > tile.bottom - nearPx);
    }
    return false;
}

bool isSameThing(const PictureBox &a, const PictureBox &b)
{
    const PictureBox common{.left = std::max(a.left, b.left),
                            .top = std::max(a.top, b.top),
                            .right = std::min(a.right, b.right),
                            .bottom = std::min(a.bottom, b.bottom)};
    // Not compared with both boxes together, or a part would not count.
    return areaOf(common) > 0.5 * std::min(areaOf(a), areaOf(b));
}

std::vector<Finding> withoutRepeats(std::vector<Finding> findings)
{
    std::ranges::stable_sort(findings, std::greater{}, &Finding::confidence);
    std::vector<Finding> kept;
    for (const Finding &finding : findings) {
        const bool known = std::ranges::any_of(
            kept, [&finding](const Finding &other) { return isSameThing(finding.box, other.box); });
        if (!known && areaOf(finding.box) > 0)
            kept.push_back(finding);
    }
    return kept;
}

} // namespace groundseen
