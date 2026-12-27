// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sources/packet_reader.h"

#include <QTest>

#include <algorithm>
#include <vector>

using namespace groundseen;

namespace {

using Bytes = std::vector<std::uint8_t>;

Bytes heartbeat(std::uint8_t systemId)
{
    mavlink_message_t message{};
    mavlink_msg_heartbeat_pack(systemId, 1, &message, MAV_TYPE_QUADROTOR, MAV_AUTOPILOT_ARDUPILOTMEGA, 0, 3,
                               MAV_STATE_ACTIVE);
    Bytes bytes(MAVLINK_MAX_PACKET_LEN);
    bytes.resize(mavlink_msg_to_send_buffer(bytes.data(), &message));
    return bytes;
}

// A message type that our dialect does not have.
Bytes unknownPacket()
{
    Bytes bytes = heartbeat(1);
    bytes[7] = 0xff;
    bytes[8] = 0xff;
    bytes[9] = 0x7f;
    return bytes;
}

Bytes joined(std::initializer_list<Bytes> parts)
{
    Bytes bytes;
    for (const Bytes &part : parts)
        bytes.insert(bytes.end(), part.begin(), part.end());
    return bytes;
}

struct Receiver {
    PacketStream stream;
    std::vector<int> systems;
    Bytes packets;

    void feed(std::span<const std::uint8_t> data)
    {
        stream.feed(data, [this](const mavlink_message_t &message, std::span<const std::uint8_t> packet) {
            systems.push_back(message.sysid);
            packets.insert(packets.end(), packet.begin(), packet.end());
        });
    }
};

} // namespace

class TestPacketStream : public QObject
{
    Q_OBJECT

private slots:
    void readsSeveralPacketsAtOnce();
    void joinsPacketFromParts();
    void skipsDamagedPacket();
    void passesUnknownPacketOn();
    void survivesNoise();
};

void TestPacketStream::readsSeveralPacketsAtOnce()
{
    Receiver receiver;
    const Bytes data = joined({heartbeat(1), heartbeat(2), heartbeat(3)});
    receiver.feed(data);
    QCOMPARE(receiver.systems, (std::vector<int>{1, 2, 3}));
    QCOMPARE(receiver.packets, data); // exactly what arrived goes into a log
    QCOMPARE(receiver.stream.skippedByteCount(), 0u);
}

void TestPacketStream::joinsPacketFromParts()
{
    Receiver receiver;
    const Bytes data = joined({heartbeat(1), heartbeat(2)});
    for (const std::uint8_t byte : data)
        receiver.feed(std::span(&byte, 1));
    QCOMPARE(receiver.systems, (std::vector<int>{1, 2}));
    QCOMPARE(receiver.stream.skippedByteCount(), 0u);
}

void TestPacketStream::skipsDamagedPacket()
{
    Receiver receiver;
    Bytes damaged = heartbeat(2);
    damaged[12] ^= 0xff;
    receiver.feed(joined({heartbeat(1), damaged, heartbeat(3)}));
    QCOMPARE(receiver.systems, (std::vector<int>{1, 3}));
    QCOMPARE(receiver.stream.skippedByteCount(), damaged.size());
}

void TestPacketStream::passesUnknownPacketOn()
{
    Receiver receiver;
    receiver.feed(joined({unknownPacket(), heartbeat(2)}));
    QCOMPARE(receiver.systems, (std::vector<int>{1, 2}));
}

void TestPacketStream::survivesNoise()
{
    Receiver receiver;
    Bytes noise(5'000);
    std::uint32_t value = 1;
    for (std::uint8_t &byte : noise) {
        value = value * 1'103'515'245 + 12'345;
        byte = std::uint8_t(value >> 16);
    }
    receiver.feed(noise);
    // The noise may end with something that looks like the start of a packet.
    for (int i = 0; i < 20; ++i)
        receiver.feed(heartbeat(7));
    QVERIFY(std::ranges::count(receiver.systems, 7) >= 5);
}

QTEST_GUILESS_MAIN(TestPacketStream)
#include "tst_packet_stream.moc"
