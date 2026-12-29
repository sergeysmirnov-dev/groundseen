// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"
#include "klv/klv_packet.h"

#include <span>

namespace groundseen {

// Where the camera points, counted from the north and the horizon. Empty without the heading of
// the aircraft or without the angles of the camera.
[[nodiscard]] std::optional<CameraAngleSample> cameraAngleOf(const KlvTelemetry &telemetry);

// The same data as from a telemetry log. Packets without a time are left out. Heights are counted
// from the ground in the middle of the first picture; if the video does not tell where that is,
// there are none.
[[nodiscard]] VehicleData vehicleOf(std::span<const KlvTelemetry> telemetry);

} // namespace groundseen
