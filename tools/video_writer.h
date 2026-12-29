// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

#include <cstdint>
#include <memory>

// Makes videos for the tests and for a demonstration. The ending of the name chooses the
// container: .ts, .mp4 or .mkv.
class VideoWriter
{
public:
    struct Settings {
        QSize size{320, 180};
        int framesPerSecond = 25;
        int keyFrameEvery = 25;
        int bFrames = 0; // they are stored in another order than they are shown
        // The encoder that every FFmpeg has. On Windows h264_mf makes smaller files.
        QString encoder = QStringLiteral("mpeg2video");
        int bitsPerSecond = 2'000'000;
        bool withKlv = false;
        QByteArray creationTime; // ISO 8601, for the header of an MP4 file
    };

    VideoWriter(const QString &path, const Settings &settings);
    ~VideoWriter(); // finishes the file

    [[nodiscard]] bool isOpen() const;
    // The next picture, of the size from the settings.
    bool addPicture(const QImage &picture);
    // Belongs to the next picture.
    bool addKlv(const QByteArray &bytes);

private:
    struct Encoder;
    std::unique_ptr<Encoder> m_encoder;
};
