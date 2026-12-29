// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/video_index.h"

#include "video/ffmpeg.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>

#include <algorithm>
#include <cstring>
#include <limits>

namespace video {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("VideoFile", text);
}

std::int64_t microseconds(std::int64_t timestamp, const AVStream &stream)
{
    return av_rescale_q(timestamp, stream.time_base, AV_TIME_BASE_Q);
}

// The first of them that is known.
std::int64_t knownOf(std::int64_t timestamp, std::int64_t other)
{
    return timestamp != AV_NOPTS_VALUE ? timestamp : other;
}

bool isMp4(const AVFormatContext &format)
{
    return std::strstr(format.iformat->name, "mp4") != nullptr;
}

bool hasKlv(const AVFormatContext &format)
{
    return std::any_of(format.streams, format.streams + format.nb_streams, [](const AVStream *stream) {
        return stream->codecpar->codec_id == AV_CODEC_ID_SMPTE_KLV;
    });
}

std::optional<std::int64_t> creationTimeOf(const AVFormatContext &format)
{
    const AVDictionaryEntry *entry = av_dict_get(format.metadata, "creation_time", nullptr, 0);
    if (!entry)
        return std::nullopt;
    QDateTime time = QDateTime::fromString(QString::fromLatin1(entry->value).left(19), Qt::ISODate);
    time.setTimeZone(QTimeZone::UTC);
    // A camera without a clock writes zero.
    if (!time.isValid() || time.toSecsSinceEpoch() <= 0)
        return std::nullopt;
    return time.toMSecsSinceEpoch() * 1000;
}

// The file has its own table of contents.
void takeTableOf(AVStream &stream, VideoIndex &index)
{
    for (int i = 0; i < avformat_index_get_entries_count(&stream); ++i) {
        const AVIndexEntry *entry = avformat_index_get_entry(&stream, i);
        if (entry->flags & AVINDEX_KEYFRAME)
            index.keyFrames.push_back({.timestamp = entry->timestamp, .position = entry->pos});
    }
    index.startTimestamp = knownOf(stream.start_time, 0);
    index.durationUs = microseconds(knownOf(stream.duration, 0), stream);
}

void readWholeFile(AVFormatContext &format, const AVStream &stream, VideoIndex &index, const IndexProgress &progress)
{
    const PacketPtr packet(av_packet_alloc());
    const std::int64_t fileSize = avio_size(format.pb);
    std::int64_t first = std::numeric_limits<std::int64_t>::max();
    std::int64_t end = std::numeric_limits<std::int64_t>::min();
    std::int64_t latestUs = 0;
    int untilReport = 0;

    while (av_read_frame(&format, packet.get()) >= 0) {
        const AVStream &source = *format.streams[packet->stream_index];
        if (&source == &stream) {
            const std::int64_t timestamp = knownOf(packet->pts, packet->dts);
            if (timestamp != AV_NOPTS_VALUE) {
                if (packet->flags & AV_PKT_FLAG_KEY)
                    index.keyFrames.push_back({.timestamp = timestamp, .position = packet->pos});
                first = std::min(first, timestamp);
                end = std::max(end, timestamp + packet->duration);
                latestUs = microseconds(knownOf(packet->dts, timestamp), stream);
            }
        } else if (source.codecpar->codec_id == AV_CODEC_ID_SMPTE_KLV) {
            // Some cameras send this data without a time. It belongs to the pictures next to it.
            const std::int64_t timeUs = packet->pts != AV_NOPTS_VALUE ? microseconds(packet->pts, source) : latestUs;
            index.klvPackets.push_back(
                {.timeUs = timeUs, .bytes = QByteArray(reinterpret_cast<const char *>(packet->data), packet->size)});
        }
        av_packet_unref(packet.get());

        if (--untilReport < 0 && progress) {
            untilReport = 500;
            if (!progress(fileSize > 0 ? double(avio_tell(format.pb)) / double(fileSize) : 0)) {
                index.errorText = tr("Stopped.");
                return;
            }
        }
    }
    if (first > end)
        return;
    index.startTimestamp = first;
    index.durationUs = microseconds(end - first, stream);
    const std::int64_t startUs = microseconds(first, stream);
    for (DataPacket &data : index.klvPackets)
        data.timeUs -= startUs;
}

} // namespace

OpenedFile openFile(const QString &path)
{
    OpenedFile file;
    if (avformat_version() >> 16 != LIBAVFORMAT_VERSION_MAJOR || avcodec_version() >> 16 != LIBAVCODEC_VERSION_MAJOR) {
        file.errorText = tr("The FFmpeg libraries next to the program have another version.");
        return file;
    }
    AVFormatContext *format = nullptr;
    const int result = avformat_open_input(&format, path.toUtf8().constData(), nullptr, nullptr);
    file.format.reset(format);
    if (result < 0) {
        file.errorText = tr("Cannot open the video.");
        return file;
    }
    int number = -1;
    if (avformat_find_stream_info(format, nullptr) >= 0)
        number = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (number < 0)
        file.errorText = tr("The file has no video.");
    else
        file.video = format->streams[number];
    return file;
}

std::shared_ptr<const VideoIndex> readVideoIndex(const QString &path, const IndexProgress &progress)
{
    const auto index = std::make_shared<VideoIndex>();
    const OpenedFile file = openFile(path);
    index->errorText = file.errorText;
    if (!file.video)
        return index;

    index->seekByPosition = std::strcmp(file.format->iformat->name, "mpegts") == 0;
    index->pictureSize = {file.video->codecpar->width, file.video->codecpar->height};
    index->createdUs = creationTimeOf(*file.format);
    if (isMp4(*file.format) && !hasKlv(*file.format))
        takeTableOf(*file.video, *index);
    else
        readWholeFile(*file.format, *file.video, *index, progress);

    if (index->errorText.isEmpty() && index->keyFrames.empty())
        index->errorText = tr("The file has no picture that can be shown.");
    std::ranges::stable_sort(index->keyFrames, {}, &VideoIndex::KeyFrame::timestamp);
    return index;
}

} // namespace video
