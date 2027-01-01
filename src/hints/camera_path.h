// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "hints/picture_shift.h"

#include <cstdint>

namespace groundseen {

// Where a picture lies on the strip that all pictures of a video form, in widths of a picture.
struct Look {
    std::int64_t timeUs = 0;
    double right = 0;
    double down = 0;
};

// Between two pictures that show different places. Nobody walks that far.
inline constexpr double kOtherPlace = 100;

// Follows a camera from picture to picture.
class CameraPath
{
public:
    Look add(SmallPicture picture, std::int64_t timeUs);

private:
    // Everything is measured from one picture as long as it is in sight, so small errors do not add up.
    SmallPicture m_from;
    Look m_fromLook;
};

} // namespace groundseen
