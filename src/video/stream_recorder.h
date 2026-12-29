// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "video/ffmpeg.h"
#include "video/video_index.h"

#include <QString>

#include <cstdint>
#include <memory>

namespace video {

// Writes a stream into a transport stream file as it comes, without a new compression. Every packet is
// on the disk at once: the file can be watched while it grows, and nothing is lost if the program stops.
class StreamRecorder
{
public:
    // Takes the video and the KLV track of the source.
    StreamRecorder(const QString &path, const AVFormatContext &source, const AVStream &video);
    ~StreamRecorder(); // finishes the file

    [[nodiscard]] QString errorText() const { return m_errorText; } // empty on success
    [[nodiscard]] QString path() const { return m_path; }

    enum class Result {
        Written,
        Skipped,
        TimeBroken, // the camera has started its clock again, so another file is needed
        Failed,
    };
    // The packet keeps its data. The first one that is written is a key frame.
    Result write(const AVPacket &packet);

    // The time of the source at which the file begins.
    [[nodiscard]] std::int64_t firstUs() const { return m_firstUs; }

    // What is in the file by now, as readVideoIndex() would find it. Nullptr before the first picture.
    [[nodiscard]] std::shared_ptr<const VideoIndex> index() const;

private:
    struct FileDeleter {
        void operator()(AVFormatContext *format) const;
    };

    // Returns the reason when it cannot.
    QString open(const AVFormatContext &source, const AVStream &video);

    QString m_path;
    QString m_errorText;
    std::unique_ptr<AVFormatContext, FileDeleter> m_file;
    PacketPtr m_packet{av_packet_alloc()};
    AVRational m_videoUnit{};
    AVRational m_dataUnit{};
    int m_videoNumber = -1; // in the source
    int m_dataNumber = -1;
    std::int64_t m_firstUs = 0; // time of the source
    std::int64_t m_lastUs = 0;
    std::int64_t m_lastDts = AV_NOPTS_VALUE; // time of the file
    std::int64_t m_lastDataDts = AV_NOPTS_VALUE;
    VideoIndex m_index;
};

} // namespace video
