// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "klv_writer.h"
#include "video_writer.h"

#include <QImage>
#include <QPainter>

#include <cstdint>

// Every picture of a test video shows its own number in black and white blocks, so a test reads
// from the picture itself which one it got.
inline constexpr int kNumberBits = 10;

inline QImage numberedPicture(const QSize &size, int number)
{
    QImage picture(size, QImage::Format_RGB32);
    picture.fill(QColor(90, 120, 70));
    QPainter painter(&picture);
    const int width = size.width() / kNumberBits;
    for (int bit = 0; bit < kNumberBits; ++bit)
        painter.fillRect(bit * width, 0, width, size.height() / 4, (number >> bit) & 1 ? Qt::white : Qt::black);
    return picture;
}

inline int numberOf(const QImage &picture)
{
    if (picture.isNull())
        return -1;
    const int width = picture.width() / kNumberBits;
    int number = 0;
    for (int bit = 0; bit < kNumberBits; ++bit) {
        if (qGray(picture.pixel(bit * width + width / 2, picture.height() / 8)) > 128)
            number |= 1 << bit;
    }
    return number;
}

inline bool writeNumberedVideo(const QString &path, const VideoWriter::Settings &settings, int pictureCount)
{
    VideoWriter writer(path, settings);
    for (int number = 0; number < pictureCount; ++number) {
        if (settings.withKlv && number % 5 == 0 && !writer.addKlv("klv " + QByteArray::number(number)))
            return false;
        if (!writer.addPicture(numberedPicture(settings.size, number)))
            return false;
    }
    return writer.isOpen();
}

// A drone that flies north at 10 m/s, 50 m over the ground, and looks straight down.
inline groundseen::KlvTelemetry telemetryAt(std::int64_t startUs, double timeS)
{
    return {.timestampUs = startUs + std::int64_t(timeS * 1e6),
            .headingDeg = 0,
            .pitchDeg = 0,
            .rollDeg = 0,
            .latitudeDeg = -35.3633 + timeS * 10 / 111'320,
            .longitudeDeg = 149.1652,
            .heightM = 634,
            .horizontalFovDeg = 60,
            .cameraAzimuthDeg = 0,
            .cameraElevationDeg = -90,
            .cameraRollDeg = 0,
            .centerHeightM = 584};
}

inline bool writeFlightVideo(const QString &path, std::int64_t startUs, int seconds)
{
    const VideoWriter::Settings settings{.withKlv = true};
    VideoWriter writer(path, settings);
    for (int number = 0; number < seconds * settings.framesPerSecond; ++number) {
        const double timeS = double(number) / settings.framesPerSecond;
        if (number % 5 == 0 && !writer.addKlv(klvPacketOf(telemetryAt(startUs, timeS))))
            return false;
        if (!writer.addPicture(numberedPicture(settings.size, number)))
            return false;
    }
    return writer.isOpen();
}
