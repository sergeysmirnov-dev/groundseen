// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "klv/klv_packet.h"

#include <algorithm>
#include <cstddef>

namespace groundseen {

namespace {

using Bytes = std::span<const std::uint8_t>;

// Reads from the front. After the first failure everything else fails too.
class Reader
{
public:
    explicit Reader(Bytes bytes) : m_rest(bytes) {}

    [[nodiscard]] bool ok() const { return m_ok; }
    [[nodiscard]] bool atEnd() const { return m_rest.empty(); }
    [[nodiscard]] std::size_t left() const { return m_rest.size(); }

    Bytes take(std::uint64_t count)
    {
        if (count > m_rest.size()) {
            m_ok = false;
            m_rest = {};
            return {};
        }
        const Bytes taken = m_rest.first(std::size_t(count));
        m_rest = m_rest.subspan(std::size_t(count));
        return taken;
    }

    std::uint8_t takeByte()
    {
        const Bytes byte = take(1);
        return byte.empty() ? 0 : byte[0];
    }

    // Seven bits in each byte, the highest bit says that there is another one.
    std::uint64_t takeTag()
    {
        std::uint64_t tag = 0;
        std::uint8_t byte = 0;
        do {
            byte = takeByte();
            tag = tag << 7 | (byte & 0x7F);
        } while (byte & 0x80);
        return tag;
    }

    // One byte up to 127, otherwise the number of bytes that hold the length.
    std::uint64_t takeLength()
    {
        const std::uint8_t first = takeByte();
        if (!(first & 0x80))
            return first;
        std::uint64_t length = 0;
        for (const std::uint8_t byte : take(first & 0x7F))
            length = length << 8 | byte;
        return length;
    }

private:
    Bytes m_rest;
    bool m_ok = true;
};

std::optional<std::uint64_t> unsignedOf(Bytes value, std::size_t size)
{
    if (value.size() != size)
        return std::nullopt;
    std::uint64_t number = 0;
    for (const std::uint8_t byte : value)
        number = number << 8 | byte;
    return number;
}

// The whole range of the number stands for the range of the value.
std::optional<double> scaled(Bytes value, std::size_t size, double from, double to)
{
    const auto number = unsignedOf(value, size);
    if (!number)
        return std::nullopt;
    const double highest = double((std::uint64_t(1) << (8 * size)) - 1);
    return from + double(*number) * (to - from) / highest;
}

// The same around zero. The lowest number means that the value is unknown or out of range.
std::optional<double> scaledAroundZero(Bytes value, std::size_t size, double limit)
{
    const auto number = unsignedOf(value, size);
    if (!number)
        return std::nullopt;
    const std::int64_t full = std::int64_t(1) << (8 * size);
    const std::int64_t whole = std::int64_t(*number) >= full / 2 ? std::int64_t(*number) - full : std::int64_t(*number);
    if (whole == -full / 2)
        return std::nullopt;
    return double(whole) * limit / double(full / 2 - 1);
}

void readItem(std::uint64_t tag, Bytes value, KlvTelemetry &telemetry)
{
    constexpr double lowestM = -900;
    constexpr double highestM = 19'000;
    switch (tag) {
    case 2:
        if (const auto time = unsignedOf(value, 8))
            telemetry.timestampUs = std::int64_t(*time);
        break;
    case 5:
        telemetry.headingDeg = scaled(value, 2, 0, 360);
        break;
    // The first two only reach 20 and 50 degrees, the last two have no such limit.
    case 6:
        if (!telemetry.pitchDeg)
            telemetry.pitchDeg = scaledAroundZero(value, 2, 20);
        break;
    case 7:
        if (!telemetry.rollDeg)
            telemetry.rollDeg = scaledAroundZero(value, 2, 50);
        break;
    case 90:
        if (const auto pitchDeg = scaledAroundZero(value, 4, 90))
            telemetry.pitchDeg = pitchDeg;
        break;
    case 91:
        if (const auto rollDeg = scaledAroundZero(value, 4, 90))
            telemetry.rollDeg = rollDeg;
        break;
    case 13:
        telemetry.latitudeDeg = scaledAroundZero(value, 4, 90);
        break;
    case 14:
        telemetry.longitudeDeg = scaledAroundZero(value, 4, 180);
        break;
    case 15:
        telemetry.heightM = scaled(value, 2, lowestM, highestM);
        break;
    case 16:
        telemetry.horizontalFovDeg = scaled(value, 2, 0, 180);
        break;
    case 18:
        telemetry.cameraAzimuthDeg = scaled(value, 4, 0, 360);
        break;
    case 19:
        telemetry.cameraElevationDeg = scaledAroundZero(value, 4, 180);
        break;
    case 20:
        telemetry.cameraRollDeg = scaled(value, 4, 0, 360);
        break;
    case 21:
        telemetry.slantRangeM = scaled(value, 4, 0, 5'000'000);
        break;
    case 25:
        telemetry.centerHeightM = scaled(value, 2, lowestM, highestM);
        break;
    default:
        break;
    }
}

// Empty when the packet is damaged. It begins with the key, headerSize is up to the first item.
std::optional<KlvTelemetry> parsePacket(Bytes packet, std::size_t headerSize)
{
    KlvTelemetry telemetry;
    Reader reader(packet.subspan(headerSize));
    while (!reader.atEnd()) {
        const std::uint64_t tag = reader.takeTag();
        const Bytes value = reader.take(reader.takeLength());
        if (!reader.ok())
            return std::nullopt;
        if (tag == 1) {
            const auto sum = unsignedOf(value, 2);
            const std::size_t summed = packet.size() - reader.left() - value.size();
            if (!sum || *sum != klvChecksum(packet.first(summed)))
                return std::nullopt;
            return telemetry; // always the last item
        }
        readItem(tag, value, telemetry);
    }
    return std::nullopt; // a packet must have a checksum
}

} // namespace

std::uint16_t klvChecksum(std::span<const std::uint8_t> bytes)
{
    std::uint16_t sum = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i)
        sum = std::uint16_t(sum + (i % 2 == 0 ? bytes[i] << 8 : bytes[i]));
    return sum;
}

KlvContent parseKlv(std::span<const std::uint8_t> bytes)
{
    KlvContent content;
    for (;;) {
        const auto key = std::ranges::search(bytes, kKlvKey);
        if (key.empty())
            return content;
        bytes = bytes.subspan(std::size_t(key.begin() - bytes.begin()));

        Reader reader(bytes.subspan(std::size(kKlvKey)));
        const std::uint64_t length = reader.takeLength();
        const std::size_t headerSize = bytes.size() - reader.left();
        std::optional<KlvTelemetry> telemetry;
        if (reader.ok() && length <= reader.left())
            telemetry = parsePacket(bytes.first(headerSize + std::size_t(length)), headerSize);
        if (telemetry) {
            content.packets.push_back(*telemetry);
            bytes = bytes.subspan(headerSize + std::size_t(length));
        } else {
            // The length may be wrong as well, so the search goes on right after the key.
            ++content.damagedCount;
            bytes = bytes.subspan(std::size(kKlvKey));
        }
    }
}

} // namespace groundseen
