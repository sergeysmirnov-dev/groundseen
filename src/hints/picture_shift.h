// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "hints/person_finder.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace groundseen {

// A picture made small and gray: enough to see how the camera moved.
struct SmallPicture {
    int widthPx = 0;
    int heightPx = 0;
    std::vector<std::uint8_t> gray;
};

[[nodiscard]] SmallPicture smallPictureOf(const PictureData &picture);
// Of a picture that has one byte for each point.
[[nodiscard]] SmallPicture smallPictureOf(const std::uint8_t *gray, int widthPx, int heightPx, std::ptrdiff_t bytesPerLine);

// How far the ground moved in the picture. Both are parts of the width of the picture.
struct PictureShift {
    double right = 0;
    double down = 0;
};

// Lays one picture over the other where they fit best. Empty when they show different places. Turns
// and changes of the height are not looked for: between two close pictures they are small.
[[nodiscard]] std::optional<PictureShift> shiftBetween(const SmallPicture &before, const SmallPicture &after);

// Water or even grass: nothing in it tells whether the camera has moved.
[[nodiscard]] bool isPlain(const SmallPicture &picture);

} // namespace groundseen
