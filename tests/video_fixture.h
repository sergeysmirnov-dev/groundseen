// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "video_writer.h"

#include <QImage>
#include <QPainter>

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
