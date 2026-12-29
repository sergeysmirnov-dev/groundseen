// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace video {

// One packet of the KLV track, as it is in the file.
struct DataPacket {
    std::int64_t timeUs = 0; // from the first picture, may be negative
    QByteArray bytes;
};

// What has to be known about a file before any picture of it can be found. A transport stream has
// no table of contents, so it is read once from the beginning to the end.
struct VideoIndex {
    // A picture that can be decoded without the ones before it.
    struct KeyFrame {
        std::int64_t timestamp = 0; // in units of the stream
        std::int64_t position = 0;  // in the file
    };

    std::vector<KeyFrame> keyFrames; // sorted, never empty
    std::int64_t startTimestamp = 0;
    std::int64_t durationUs = 0;
    QSize pictureSize;
    std::optional<std::int64_t> createdUs; // Unix time that the camera wrote into the file
    std::vector<DataPacket> klvPackets;
    bool seekByPosition = false;
    QString errorText; // empty on success
};

// Gets the part that has been read, from 0 to 1. Returns false to stop.
using IndexProgress = std::function<bool(double)>;

// Slow for large files, so call it from a worker thread.
[[nodiscard]] std::shared_ptr<const VideoIndex> readVideoIndex(const QString &path,
                                                               const IndexProgress &progress = {});

} // namespace video
