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

// The edge of a tile may cut a person, so a part inside a larger box is a repeat as well. That is
// why the common area is compared with the smaller box and not with both together.
bool isSame(const PictureBox &a, const PictureBox &b)
{
    const PictureBox common{.left = std::max(a.left, b.left),
                            .top = std::max(a.top, b.top),
                            .right = std::min(a.right, b.right),
                            .bottom = std::min(a.bottom, b.bottom)};
    return areaOf(common) > 0.5 * std::min(areaOf(a), areaOf(b));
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

std::vector<Finding> withoutRepeats(std::vector<Finding> findings)
{
    std::ranges::stable_sort(findings, std::greater{}, &Finding::confidence);
    std::vector<Finding> kept;
    for (const Finding &finding : findings) {
        const bool known = std::ranges::any_of(
            kept, [&finding](const Finding &other) { return isSame(finding.box, other.box); });
        if (!known && areaOf(finding.box) > 0)
            kept.push_back(finding);
    }
    return kept;
}

} // namespace groundseen
