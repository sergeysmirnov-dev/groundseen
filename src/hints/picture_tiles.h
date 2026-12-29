// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

namespace groundseen {

// A rectangle in the picture, in pixels from its top left corner.
struct PictureBox {
    double left = 0;
    double top = 0;
    double right = 0;
    double bottom = 0;

    bool operator==(const PictureBox &) const = default;
};

// Something in the picture that may be a person.
struct Finding {
    PictureBox box;
    double confidence = 0; // from 0 to 1, how sure the model is; this is not a probability
};

// A model takes a small square picture. A person from the air is only some tens of pixels high and
// would vanish if the whole frame were made that small, so the frame is cut into squares of this
// size. Neighbours overlap: a person on the edge of one is whole in the other. A frame that is
// smaller than a square gives one tile that reaches over its edge.
[[nodiscard]] std::vector<PictureBox> tilesOf(int widthPx, int heightPx, int tilePx, int overlapPx);

// A person cut by the edge of a tile sometimes gives a long thin strip along this edge. It says
// nothing about the place, and the neighbour sees the person whole.
[[nodiscard]] bool isStripAtSeam(const PictureBox &box, const PictureBox &tile, int widthPx, int heightPx);

// The edge of a tile may cut a person, so a part inside a larger box is the same thing as well.
[[nodiscard]] bool isSameThing(const PictureBox &a, const PictureBox &b);

// Leaves one finding where tiles overlap or the model has found the same thing twice. The surest
// come first.
[[nodiscard]] std::vector<Finding> withoutRepeats(std::vector<Finding> findings);

} // namespace groundseen
