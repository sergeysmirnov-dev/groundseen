// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/packet_reader.h"

namespace groundseen {

bool isPacketStart(std::uint8_t byte)
{
    return byte == MAVLINK_STX || byte == MAVLINK_STX_MAVLINK1;
}

Packet readPacket(std::span<const std::uint8_t> data, mavlink_message_t &message)
{
    if (data.empty())
        return {PacketResult::Incomplete, 0};
    if (!isPacketStart(data[0]))
        return {};

    mavlink_status_t status{};
    for (std::size_t i = 0; i < data.size(); ++i) {
        const auto framing =
            mavlink_frame_char_buffer(&message, &status, data[i], nullptr, nullptr);
        if (framing == MAVLINK_FRAMING_OK)
            return {PacketResult::Ok, i + 1};
        if (framing != MAVLINK_FRAMING_INCOMPLETE) {
            // The checksum depends on the message definition, so without one
            // the parser always reports a bad checksum.
            const bool known = mavlink_get_msg_entry(message.msgid) != nullptr;
            return {known ? PacketResult::Damaged : PacketResult::Unknown, i + 1};
        }
        if (status.parse_state == MAVLINK_PARSE_STATE_IDLE)
            return {};
    }
    return {PacketResult::Incomplete, data.size()};
}

void PacketStream::feed(std::span<const std::uint8_t> data, const PacketHandler &onPacket)
{
    m_buffer.insert(m_buffer.end(), data.begin(), data.end());
    const std::span<const std::uint8_t> buffer = m_buffer;
    mavlink_message_t message{};
    std::size_t offset = 0;
    while (offset < buffer.size()) {
        const Packet packet = readPacket(buffer.subspan(offset), message);
        if (packet.result == PacketResult::Incomplete)
            break;
        const std::size_t nextOffset = offset + packet.size;
        // Nothing proves that an unknown packet is not damaged, except the start of the next one.
        const bool endsWell = nextOffset == buffer.size()
            || (nextOffset < buffer.size() && isPacketStart(buffer[nextOffset]));
        if (packet.result == PacketResult::Ok || (packet.result == PacketResult::Unknown && endsWell)) {
            onPacket(message, buffer.subspan(offset, packet.size));
            offset = nextOffset;
        } else {
            ++m_skippedByteCount;
            ++offset;
        }
    }
    m_buffer.erase(m_buffer.begin(), m_buffer.begin() + std::ptrdiff_t(offset));
}

} // namespace groundseen
