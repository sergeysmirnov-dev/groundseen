// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "klv_writer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace groundseen;

namespace {

void addNumber(QByteArray &bytes, std::uint64_t number, int size)
{
    for (int i = size - 1; i >= 0; --i)
        bytes.append(char(number >> (8 * i)));
}

void addItem(QByteArray &items, int tag, std::uint64_t number, int size)
{
    items.append(char(tag));
    items.append(char(size));
    addNumber(items, number, size);
}

void addScaled(QByteArray &items, int tag, const std::optional<double> &value, int size, double from, double to)
{
    if (!value)
        return;
    const double highest = std::ldexp(1, 8 * size) - 1;
    const double share = std::clamp((*value - from) / (to - from), 0.0, 1.0);
    addItem(items, tag, std::uint64_t(std::llround(share * highest)), size);
}

void addAroundZero(QByteArray &items, int tag, const std::optional<double> &value, int size, double limit)
{
    if (!value)
        return;
    const double highest = std::ldexp(1, 8 * size - 1) - 1;
    // Out of range is the lowest number.
    const std::int64_t number =
        std::abs(*value) <= limit ? std::llround(*value / limit * highest) : -std::int64_t(highest) - 1;
    addItem(items, tag, std::uint64_t(number), size);
}

} // namespace

QByteArray klvPacketOf(const KlvTelemetry &telemetry)
{
    QByteArray items;
    if (telemetry.timestampUs)
        addItem(items, 2, std::uint64_t(*telemetry.timestampUs), 8);
    addScaled(items, 5, telemetry.headingDeg, 2, 0, 360);
    addAroundZero(items, 6, telemetry.pitchDeg, 2, 20);
    addAroundZero(items, 7, telemetry.rollDeg, 2, 50);
    addAroundZero(items, 13, telemetry.latitudeDeg, 4, 90);
    addAroundZero(items, 14, telemetry.longitudeDeg, 4, 180);
    addScaled(items, 15, telemetry.heightM, 2, -900, 19'000);
    addScaled(items, 16, telemetry.horizontalFovDeg, 2, 0, 180);
    addScaled(items, 18, telemetry.cameraAzimuthDeg, 4, 0, 360);
    addAroundZero(items, 19, telemetry.cameraElevationDeg, 4, 180);
    addScaled(items, 20, telemetry.cameraRollDeg, 4, 0, 360);
    addScaled(items, 21, telemetry.slantRangeM, 4, 0, 5'000'000);
    addScaled(items, 25, telemetry.centerHeightM, 2, -900, 19'000);
    addAroundZero(items, 90, telemetry.pitchDeg, 4, 90);
    addAroundZero(items, 91, telemetry.rollDeg, 4, 90);
    return klvPacketOf(items);
}

QByteArray klvPacketOf(const QByteArray &items)
{
    QByteArray packet(reinterpret_cast<const char *>(kKlvKey), std::size(kKlvKey));
    const qsizetype length = items.size() + 4; // with the checksum item
    if (length > 127) {
        packet.append('\x82'); // the length takes two bytes
        addNumber(packet, std::uint64_t(length), 2);
    } else {
        packet.append(char(length));
    }
    packet.append(items);
    packet.append(char(1));
    packet.append(char(2));
    addNumber(packet, klvChecksum({reinterpret_cast<const std::uint8_t *>(packet.constData()), std::size_t(packet.size())}),
              2);
    return packet;
}
