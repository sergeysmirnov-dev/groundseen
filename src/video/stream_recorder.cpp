// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/stream_recorder.h"

#include <QCoreApplication>

#include <algorithm>

namespace video {

namespace {

// Cameras repeat or swap the time of single packets. A larger step back is another beginning.
constexpr std::int64_t kSmallStepUs = 1'000'000;
constexpr std::int64_t kLongestPauseUs = 10'000'000;

} // namespace

void StreamRecorder::FileDeleter::operator()(AVFormatContext *format) const
{
    if (format->pb) {
        av_write_trailer(format);
        avio_closep(&format->pb);
    }
    avformat_free_context(format);
}

StreamRecorder::StreamRecorder(const QString &path, const AVFormatContext &source, const AVStream &video)
    : m_path(path), m_videoUnit(video.time_base), m_videoNumber(video.index)
{
    m_errorText = open(source, video);
    if (!m_errorText.isEmpty())
        m_file.reset();
}

QString StreamRecorder::open(const AVFormatContext &source, const AVStream &video)
{
    const QByteArray name = m_path.toUtf8();
    AVFormatContext *file = nullptr;
    avformat_alloc_output_context2(&file, nullptr, "mpegts", name.constData());
    m_file.reset(file);
    if (!m_file)
        return QCoreApplication::translate("LiveVideo", "The video cannot be recorded.");
    m_file->flags |= AVFMT_FLAG_FLUSH_PACKETS;

    const auto addTrack = [this](const AVStream &stream) {
        AVStream *track = avformat_new_stream(m_file.get(), nullptr);
        const bool ready = track && avcodec_parameters_copy(track->codecpar, stream.codecpar) >= 0;
        if (ready)
            track->codecpar->codec_tag = 0; // the source has its own numbers for the kinds of tracks
        return ready;
    };
    bool ready = addTrack(video);
    for (unsigned i = 0; ready && m_dataNumber < 0 && i < source.nb_streams; ++i) {
        if (source.streams[i]->codecpar->codec_id == AV_CODEC_ID_SMPTE_KLV) {
            ready = addTrack(*source.streams[i]);
            m_dataNumber = int(i);
            m_dataUnit = source.streams[i]->time_base;
        }
    }
    if (!ready)
        return QCoreApplication::translate("LiveVideo", "The video cannot be recorded.");
    if (avio_open(&m_file->pb, name.constData(), AVIO_FLAG_WRITE) < 0)
        return QCoreApplication::translate("LiveVideo", "The file for the video cannot be created.");
    if (avformat_write_header(m_file.get(), nullptr) < 0)
        return QCoreApplication::translate("LiveVideo", "Video of this kind cannot be recorded.");
    m_index.seekByPosition = true;
    m_index.pictureSize = {video.codecpar->width, video.codecpar->height};
    return {};
}

StreamRecorder::~StreamRecorder() = default;

StreamRecorder::Result StreamRecorder::write(const AVPacket &packet)
{
    if (!m_file)
        return Result::Failed;
    const bool isVideo = packet.stream_index == m_videoNumber;
    const bool isKey = isVideo && (packet.flags & AV_PKT_FLAG_KEY);
    if ((!isVideo && packet.stream_index != m_dataNumber) || (m_index.keyFrames.empty() && !isKey))
        return Result::Skipped;

    const std::int64_t shown = packet.pts != AV_NOPTS_VALUE ? packet.pts : packet.dts;
    if (shown == AV_NOPTS_VALUE && isVideo)
        return Result::Skipped;
    const AVRational unit = isVideo ? m_videoUnit : m_dataUnit;
    // Data without a time belongs to the last picture.
    const std::int64_t shownUs = shown != AV_NOPTS_VALUE ? av_rescale_q(shown, unit, AV_TIME_BASE_Q) : m_lastUs;
    if (m_index.keyFrames.empty())
        m_firstUs = m_lastUs = shownUs;
    if (isVideo && (shownUs < m_lastUs - kSmallStepUs || shownUs > m_lastUs + kLongestPauseUs))
        return Result::TimeBroken;

    const AVStream &track = *m_file->streams[isVideo ? 0 : 1];
    const auto fileTimeOf = [&](std::int64_t timeUs) {
        return av_rescale_q(std::max<std::int64_t>(timeUs - m_firstUs, 0), AV_TIME_BASE_Q, track.time_base);
    };
    av_packet_unref(m_packet.get());
    if (av_packet_ref(m_packet.get(), &packet) < 0)
        return Result::Failed;
    std::int64_t &lastDts = isVideo ? m_lastDts : m_lastDataDts;
    const std::int64_t decodedUs = packet.dts != AV_NOPTS_VALUE ? av_rescale_q(packet.dts, unit, AV_TIME_BASE_Q) : shownUs;
    m_packet->pts = fileTimeOf(shownUs);
    m_packet->dts = std::min(fileTimeOf(decodedUs), m_packet->pts);
    if (lastDts != AV_NOPTS_VALUE && m_packet->dts <= lastDts) {
        m_packet->dts = lastDts + 1;
        m_packet->pts = std::max(m_packet->pts, m_packet->dts);
    }
    lastDts = m_packet->dts;
    m_packet->duration = av_rescale_q(packet.duration, unit, track.time_base);
    m_packet->stream_index = isVideo ? 0 : 1;

    const std::int64_t position = avio_tell(m_file->pb);
    const std::int64_t timeUs = av_rescale_q(m_packet->pts, track.time_base, AV_TIME_BASE_Q);
    const std::int64_t timestamp = m_packet->pts;
    if (av_write_frame(m_file.get(), m_packet.get()) < 0)
        return Result::Failed;
    if (isVideo) {
        if (isKey)
            m_index.keyFrames.push_back({.timestamp = timestamp, .position = position});
        m_lastUs = std::max(m_lastUs, shownUs);
        m_index.durationUs = std::max(m_index.durationUs, timeUs);
    } else {
        m_index.klvPackets.push_back(
            {.timeUs = timeUs, .bytes = QByteArray(reinterpret_cast<const char *>(packet.data), packet.size)});
    }
    return Result::Written;
}

std::shared_ptr<const VideoIndex> StreamRecorder::index() const
{
    return m_index.keyFrames.empty() ? nullptr : std::make_shared<const VideoIndex>(m_index);
}

} // namespace video
