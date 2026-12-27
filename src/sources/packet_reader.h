// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <mavlink/ardupilotmega/mavlink.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace groundseen {

enum class PacketResult {
    Ok,
    Unknown,    // not in our dialect: only the header and the size are known
    Damaged,
    Incomplete, // the data ends before the packet does
};

struct Packet {
    PacketResult result = PacketResult::Damaged;
    std::size_t size = 0;
};

// Expects the packet to start at the first byte of data.
[[nodiscard]] Packet readPacket(std::span<const std::uint8_t> data, mavlink_message_t &message);

[[nodiscard]] bool isPacketStart(std::uint8_t byte);

using PacketHandler =
    std::function<void(const mavlink_message_t &message, std::span<const std::uint8_t> packet)>;

// Finds packets in data that arrives in parts, for example from a network. A packet may
// begin in one part and end in the next one. Damaged bytes are skipped and counted.
class PacketStream
{
public:
    void feed(std::span<const std::uint8_t> data, const PacketHandler &onPacket);

    [[nodiscard]] std::size_t skippedByteCount() const { return m_skippedByteCount; }

private:
    std::vector<std::uint8_t> m_buffer;
    std::size_t m_skippedByteCount = 0;
};

} // namespace groundseen
