// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

namespace groundseen {

// Height of the ground above the takeoff point. The ground is flat for now; elevation
// files only have to change this function.
[[nodiscard]] inline double groundHeightAboveHomeM(const GroundPoint &)
{
    return 0;
}

} // namespace groundseen
