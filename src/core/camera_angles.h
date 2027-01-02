// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"

namespace groundseen {

// Stores the angle and notes whether it follows the lean of the drone. ArduPilot reports the servos of
// a simple gimbal, which count from the body of the drone, with the same flags as angles from the horizon.
void addCameraAngle(VehicleData &vehicle, const CameraAngleSample &angle);

// The same angle with roll and pitch from the horizon. A yaw from the nose stays as it is.
[[nodiscard]] CameraAngleSample fromHorizon(const VehicleData &vehicle, const CameraAngleSample &angle);

} // namespace groundseen
