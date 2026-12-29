// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "video/video_index.h"

#include <QString>
#include <QVideoFrame>

#include <cstdint>
#include <memory>
#include <optional>

namespace video {

struct Picture {
    std::int64_t timeUs = 0; // from the first picture
    QVideoFrame frame;
};

// Finds the exact picture for a moment. Going forward costs one decoded picture at a time, so the
// same call serves both jumps and playback.
class VideoFile
{
public:
    // The index has to be read from the same file.
    VideoFile(const QString &path, std::shared_ptr<const VideoIndex> index);
    ~VideoFile();

    [[nodiscard]] QString errorText() const; // empty on success
    [[nodiscard]] const VideoIndex &index() const;
    // For a file that is still being written.
    void setIndex(std::shared_ptr<const VideoIndex> index);

    // The picture on the screen at this moment: the last one that has begun. The first and the last
    // one stand for everything before and after them. Empty when nothing can be decoded.
    [[nodiscard]] std::optional<Picture> pictureAt(std::int64_t timeUs);

private:
    struct Decoder;
    std::unique_ptr<Decoder> m_decoder;
};

} // namespace video
