// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "coverage/camera_view.h"

#include <optional>

namespace groundseen {

// How long a standing person is in the picture. From above only the shoulders are seen. When this
// is less than the model needs, no hint does not mean anything.
[[nodiscard]] double personLengthPx(const GroundLook &look);
// The same at the best part of the picture: near its edges the camera sees people more from the side.
// Empty when the ground is not in the picture.
[[nodiscard]] std::optional<double> longestPersonPx(const CameraView &view, const Ground &ground = {});

} // namespace groundseen
