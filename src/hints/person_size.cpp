// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/person_size.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace groundseen {

double personLengthPx(const GroundLook &look)
{
    constexpr double shouldersM = 0.5;
    constexpr double heightM = 1.7;
    const double angle = look.angleDeg * std::numbers::pi / 180;
    // On the ground a pixel is stretched away from the camera. A person stands across the ray.
    const double pixelM = look.cmPerPixel / 100 * std::cos(angle);
    return pixelM > 0 ? (shouldersM * std::cos(angle) + heightM * std::sin(angle)) / pixelM : 0;
}

std::optional<double> longestPersonPx(const CameraView &view, const Ground &ground)
{
    std::optional<double> longestPx;
    for (const PicturePlace &part : {PicturePlace{0.5, 0.5}, {0.5, 0.05}, {0.5, 0.95}, {0.05, 0.5}, {0.95, 0.5}}) {
        const auto place = groundOf(view, part, ground);
        const auto look = place ? lookAt(view, *place, ground) : std::nullopt;
        if (look)
            longestPx = std::max(longestPx.value_or(0), personLengthPx(*look));
    }
    return longestPx;
}

} // namespace groundseen
