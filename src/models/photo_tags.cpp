// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/photo_tags.h"

#include <QDateTime>
#include <QTimeZone>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

enum Type : std::uint16_t { Byte = 1, Ascii = 2, Short = 3, Long = 4, Rational = 5, Undefined = 7 };

template <typename Number>
QByteArray bytesOf(Number number)
{
    QByteArray bytes(sizeof(Number), Qt::Uninitialized);
    qToBigEndian(number, bytes.data());
    return bytes;
}

QByteArray rational(double value, std::uint32_t denominator)
{
    return bytesOf(std::uint32_t(std::llround(std::abs(value) * denominator))) + bytesOf(denominator);
}

// A table of tags. Values longer than four bytes lie behind the table.
class Directory
{
public:
    // The tags have to come in ascending order.
    void add(std::uint16_t tag, Type type, std::uint32_t count, const QByteArray &value)
    {
        m_entries.push_back({tag, type, count, value});
    }
    void addText(std::uint16_t tag, const QByteArray &text)
    {
        add(tag, Ascii, std::uint32_t(text.size()) + 1, text + '\0');
    }

    qsizetype size() const
    {
        qsizetype size = 2 + 12 * qsizetype(m_entries.size()) + 4;
        for (const Entry &entry : m_entries)
            size += entry.value.size() > 4 ? paddedSize(entry) : 0;
        return size;
    }

    // The offset is that of the table from the beginning of all tables.
    QByteArray bytes(qsizetype offset) const
    {
        QByteArray table = bytesOf(std::uint16_t(m_entries.size()));
        QByteArray values;
        const qsizetype valuesOffset = offset + 2 + 12 * qsizetype(m_entries.size()) + 4;
        for (const Entry &entry : m_entries) {
            table += bytesOf(entry.tag) + bytesOf(std::uint16_t(entry.type)) + bytesOf(entry.count);
            if (entry.value.size() > 4) {
                table += bytesOf(std::uint32_t(valuesOffset + values.size()));
                values += entry.value.leftJustified(paddedSize(entry), '\0');
            } else {
                table += entry.value.leftJustified(4, '\0');
            }
        }
        return table + bytesOf(std::uint32_t(0)) + values;
    }

private:
    struct Entry {
        std::uint16_t tag;
        Type type;
        std::uint32_t count;
        QByteArray value;
    };
    static qsizetype paddedSize(const Entry &entry) { return (entry.value.size() + 1) / 2 * 2; }

    std::vector<Entry> m_entries;
};

QByteArray degreesMinutesSeconds(double angleDeg)
{
    // Rounded first, so there are never 60 seconds. One unit is less than a millimetre.
    constexpr std::int64_t unitsPerSecond = 100'000;
    const std::int64_t units = std::llround(std::abs(angleDeg) * 3600 * unitsPerSecond);
    const auto part = [](std::int64_t value, std::uint32_t denominator) {
        return bytesOf(std::uint32_t(value)) + bytesOf(denominator);
    };
    return part(units / (3600 * unitsPerSecond), 1) + part(units / (60 * unitsPerSecond) % 60, 1)
        + part(units % (60 * unitsPerSecond), std::uint32_t(unitsPerSecond));
}

Directory photoDirectory(const PhotoTags &tags, const QDateTime &taken)
{
    Directory photo;
    photo.add(0x9000, Undefined, 4, "0232"); // version of Exif
    photo.addText(0x9003, taken.toString(QStringLiteral("yyyy:MM:dd HH:mm:ss")).toLatin1());
    photo.addText(0x9011, "+00:00");
    photo.addText(0x9291, taken.toString(QStringLiteral("zzz")).toLatin1());
    photo.add(0xA002, Long, 1, bytesOf(std::uint32_t(tags.size.width())));
    photo.add(0xA003, Long, 1, bytesOf(std::uint32_t(tags.size.height())));
    if (tags.horizontalFovDeg) {
        // Of a camera with a frame 36 mm wide and the same view angle.
        const double focalMm = 18 / std::tan(*tags.horizontalFovDeg / 2 * std::numbers::pi / 180);
        photo.add(0xA405, Short, 1, bytesOf(std::uint16_t(std::clamp(std::round(focalMm), 1.0, 65535.0))));
    }
    return photo;
}

Directory placeDirectory(const PhotoTags &tags, const QDateTime &taken)
{
    Directory place;
    place.add(0x00, Byte, 4, QByteArray("\x02\x03\x00\x00", 4));
    place.addText(0x01, tags.latitudeDeg < 0 ? "S" : "N");
    place.add(0x02, Rational, 3, degreesMinutesSeconds(tags.latitudeDeg));
    place.addText(0x03, tags.longitudeDeg < 0 ? "W" : "E");
    place.add(0x04, Rational, 3, degreesMinutesSeconds(tags.longitudeDeg));
    if (tags.heightAboveSeaM) {
        place.add(0x05, Byte, 1, QByteArray(1, *tags.heightAboveSeaM < 0 ? '\1' : '\0'));
        place.add(0x06, Rational, 1, rational(*tags.heightAboveSeaM, 1000));
    }
    const QTime time = taken.time();
    place.add(0x07, Rational, 3,
              rational(time.hour(), 1) + rational(time.minute(), 1) + rational(time.second() + time.msec() / 1000.0, 1000));
    if (tags.directionDeg) {
        place.addText(0x10, "T"); // from the true north
        place.add(0x11, Rational, 1, rational(*tags.directionDeg, 100));
    }
    place.addText(0x1D, taken.toString(QStringLiteral("yyyy:MM:dd")).toLatin1());
    return place;
}

} // namespace

QByteArray withTags(const QByteArray &jpeg, const PhotoTags &tags)
{
    const QByteArray start("\xFF\xD8", 2);
    if (!jpeg.startsWith(start))
        return {};

    const QDateTime taken = QDateTime::fromMSecsSinceEpoch(tags.takenUs / 1000, QTimeZone::UTC);
    const Directory photo = photoDirectory(tags, taken);
    const Directory place = placeDirectory(tags, taken);
    const auto mainWith = [&](qsizetype photoOffset, qsizetype placeOffset) {
        Directory main;
        main.addText(0x0131, "GroundSeen");
        main.addText(0x0132, taken.toString(QStringLiteral("yyyy:MM:dd HH:mm:ss")).toLatin1());
        main.add(0x8769, Long, 1, bytesOf(std::uint32_t(photoOffset)));
        main.add(0x8825, Long, 1, bytesOf(std::uint32_t(placeOffset)));
        return main;
    };
    const QByteArray header = "MM" + bytesOf(std::uint16_t(42)) + bytesOf(std::uint32_t(8));
    const qsizetype photoOffset = header.size() + mainWith(0, 0).size();
    const qsizetype placeOffset = photoOffset + photo.size();
    const QByteArray tables = header + mainWith(photoOffset, placeOffset).bytes(header.size())
        + photo.bytes(photoOffset) + place.bytes(placeOffset);

    const QByteArray name("Exif\0\0", 6);
    const auto length = std::uint16_t(2 + name.size() + tables.size());
    return start + QByteArray("\xFF\xE1", 2) + bytesOf(length) + name + tables + jpeg.sliced(start.size());
}
