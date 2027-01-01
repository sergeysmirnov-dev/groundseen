// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/camera_path.h"

#include <cmath>
#include <utility>

namespace groundseen {

Look nextLook(const Look &last, const SmallPicture &before, const SmallPicture &now, std::int64_t timeUs)
{
    // When the ground goes to the left, the camera goes to the right.
    if (const auto shift = shiftBetween(before, now))
        return {timeUs, last.right - shift->right, last.down - shift->down};
    return {timeUs, last.right + (isPlain(before) || isPlain(now) ? kUnknownWay : kOtherPlace), last.down};
}

Look CameraPath::add(SmallPicture picture, std::int64_t timeUs)
{
    constexpr double farAway = 0.15;
    const Look look = m_from.gray.empty() ? Look{.timeUs = timeUs} : nextLook(m_fromLook, m_from, picture, timeUs);
    if (m_from.gray.empty() || std::hypot(look.right - m_fromLook.right, look.down - m_fromLook.down) > farAway) {
        m_from = std::move(picture);
        m_fromLook = look;
    }
    return look;
}

} // namespace groundseen
