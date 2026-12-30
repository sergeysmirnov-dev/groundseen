// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "analysis/flight_event.h"
#include "core/ground.h"

#include <vector>

namespace groundseen {

struct AnalysisSettings {
    int batteryLimitPercent = 20;
    // Usual limit in Europe, counted from the ground below. The log has the height above the takeoff
    // point, so without the heights of the ground this is only a hint.
    double altitudeLimitM = 120;
};

// Applies all rules and returns the events sorted by start time.
[[nodiscard]] std::vector<FlightEvent> analyseFlight(const VehicleData &vehicle,
                                                     const AnalysisSettings &settings,
                                                     const GroundMap &ground = {});

} // namespace groundseen
