// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/camera_path.h"

#include <cmath>
#include <utility>

namespace groundseen {

Look CameraPath::add(SmallPicture picture, std::int64_t timeUs)
{
    constexpr double farAway = 0.15;
    Look look{.timeUs = timeUs, .right = m_fromLook.right, .down = m_fromLook.down};
    const bool isFirst = m_from.gray.empty();
    const auto shift = isFirst ? std::nullopt : shiftBetween(m_from, picture);
    // When the ground goes to the left, the camera goes to the right.
    if (shift) {
        look.right -= shift->right;
        look.down -= shift->down;
    } else if (!isFirst) {
        look.right += kOtherPlace;
    }
    if (!shift || std::hypot(shift->right, shift->down) > farAway) {
        m_from = std::move(picture);
        m_fromLook = look;
    }
    return look;
}

} // namespace groundseen
