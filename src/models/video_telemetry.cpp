// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/video_telemetry.h"

#include "klv/klv_flight.h"
#include "klv/klv_packet.h"

#include <algorithm>
#include <span>
#include <vector>

using namespace groundseen;

namespace {

std::vector<KlvTelemetry> telemetryOf(const video::DataPacket &data)
{
    return parseKlv({reinterpret_cast<const std::uint8_t *>(data.bytes.constData()), std::size_t(data.bytes.size())})
        .packets;
}

} // namespace

std::optional<VehicleData> vehicleIn(const video::VideoIndex &index)
{
    std::vector<KlvTelemetry> telemetry;
    for (const video::DataPacket &data : index.klvPackets)
        std::ranges::move(telemetryOf(data), std::back_inserter(telemetry));
    VehicleData vehicle = vehicleOf(telemetry);
    if (vehicle.positions.samples().empty())
        return std::nullopt;
    return vehicle;
}

std::optional<std::int64_t> firstPictureUs(const video::VideoIndex &index)
{
    // Packets come a little early or late, so the middle one of many is taken.
    constexpr std::size_t enough = 500;
    const std::size_t step = index.klvPackets.size() / enough + 1;
    std::vector<std::int64_t> starts;
    for (std::size_t i = 0; i < index.klvPackets.size(); i += step) {
        const video::DataPacket &data = index.klvPackets[i];
        for (const KlvTelemetry &telemetry : telemetryOf(data)) {
            if (telemetry.timestampUs)
                starts.push_back(*telemetry.timestampUs - data.timeUs);
        }
    }
    if (starts.empty())
        return std::nullopt;
    const auto middle = starts.begin() + std::ptrdiff_t(starts.size() / 2);
    std::ranges::nth_element(starts, middle);
    return *middle;
}
