// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace groundseen {

// The part of a MISB ST 0601 packet that the program uses. Heights are above the sea.
struct KlvTelemetry {
    std::optional<std::int64_t> timestampUs;

    // The aircraft. Pitch is positive with the nose up, roll with the right wing down.
    std::optional<double> headingDeg;
    std::optional<double> pitchDeg;
    std::optional<double> rollDeg;

    // The camera. Its angles are counted from the aircraft.
    std::optional<double> latitudeDeg;
    std::optional<double> longitudeDeg;
    std::optional<double> heightM;
    std::optional<double> horizontalFovDeg;
    std::optional<double> cameraAzimuthDeg;
    std::optional<double> cameraElevationDeg;
    std::optional<double> cameraRollDeg;

    // The place in the middle of the picture.
    std::optional<double> slantRangeM;
    std::optional<double> centerHeightM;
};

struct KlvContent {
    std::vector<KlvTelemetry> packets;
    int damagedCount = 0; // cut or with a wrong checksum
};

// One data packet of a video usually holds one of them. Other kinds of KLV data are left out.
[[nodiscard]] KlvContent parseKlv(std::span<const std::uint8_t> bytes);

// Of all bytes from the key to the length of the checksum item.
[[nodiscard]] std::uint16_t klvChecksum(std::span<const std::uint8_t> bytes);

// Every packet begins with these 16 bytes.
inline constexpr std::uint8_t kKlvKey[] = {0x06, 0x0E, 0x2B, 0x34, 0x02, 0x0B, 0x01, 0x01,
                                           0x0E, 0x01, 0x03, 0x01, 0x01, 0x00, 0x00, 0x00};

} // namespace groundseen
