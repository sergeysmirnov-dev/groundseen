// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/video_file.h"

#include "video/ffmpeg.h"

#include <algorithm>
#include <utility>

namespace video {

struct VideoFile::Decoder {
    std::shared_ptr<const VideoIndex> index;
    OpenedFile file;
    CodecPtr codec;
    PacketPtr packet{av_packet_alloc()};
    QString errorText;
    bool atEnd = false;
    // The one to show, and the one after it: only then it is known how long the first one stays.
    FramePtr current;
    FramePtr next;

    void open(const QString &path);
    FramePtr decodeNext();
    void startFrom(const VideoIndex::KeyFrame &key);
};

void VideoFile::Decoder::open(const QString &path)
{
    errorText = index->errorText;
    if (!errorText.isEmpty())
        return;
    file = openFile(path);
    errorText = file.errorText;
    if (!file.video)
        return;
    for (unsigned i = 0; i < file.format->nb_streams; ++i) {
        if (file.format->streams[i] != file.video)
            file.format->streams[i]->discard = AVDISCARD_ALL;
    }

    codec = openDecoder(*file.video, DecoderUse::File, errorText);
}

FramePtr VideoFile::Decoder::decodeNext()
{
    FramePtr frame(av_frame_alloc());
    for (;;) {
        const int result = avcodec_receive_frame(codec.get(), frame.get());
        if (result == 0) {
            // A damaged stream may change its format in the middle.
            if (frame->best_effort_timestamp != AV_NOPTS_VALUE
                && isShowable(*frame))
                return frame;
            continue;
        }
        if (atEnd)
            return nullptr;
        // Either it needs more data, or this picture is damaged and the next one may be not.
        if (av_read_frame(file.format.get(), packet.get()) < 0) {
            atEnd = true;
            avcodec_send_packet(codec.get(), nullptr);
            continue;
        }
        if (packet->stream_index == file.video->index)
            avcodec_send_packet(codec.get(), packet.get());
        av_packet_unref(packet.get());
    }
}

void VideoFile::Decoder::startFrom(const VideoIndex::KeyFrame &key)
{
    // Asked for a time in a transport stream, FFmpeg stops at any packet, not at a key frame.
    if (index->seekByPosition)
        av_seek_frame(file.format.get(), -1, key.position, AVSEEK_FLAG_BYTE);
    else
        av_seek_frame(file.format.get(), file.video->index, key.timestamp, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(codec.get());
    atEnd = false;
    current = decodeNext();
    next = current ? decodeNext() : nullptr;
}

VideoFile::VideoFile(const QString &path, std::shared_ptr<const VideoIndex> index)
    : m_decoder(std::make_unique<Decoder>())
{
    m_decoder->index = std::move(index);
    m_decoder->open(path);
}

VideoFile::~VideoFile() = default;

QString VideoFile::errorText() const
{
    return m_decoder->errorText;
}

const VideoIndex &VideoFile::index() const
{
    return *m_decoder->index;
}

void VideoFile::setIndex(std::shared_ptr<const VideoIndex> index)
{
    m_decoder->index = std::move(index);
    // What was the end of the file is not the end any more. The next picture is looked for anew.
    if (m_decoder->atEnd)
        m_decoder->current.reset();
}

std::optional<Picture> VideoFile::pictureAt(std::int64_t timeUs)
{
    Decoder &decoder = *m_decoder;
    if (!decoder.errorText.isEmpty())
        return std::nullopt;

    const VideoIndex &index = *decoder.index;
    const AVRational unit = decoder.file.video->time_base;
    const std::int64_t wanted = index.startTimestamp + av_rescale_q(timeUs, AV_TIME_BASE_Q, unit);
    const auto startOf = [](const FramePtr &frame) { return frame->best_effort_timestamp; };

    auto key = std::ranges::upper_bound(index.keyFrames, wanted, {}, &VideoIndex::KeyFrame::timestamp);
    if (key != index.keyFrames.begin())
        --key;
    const bool back = !decoder.current || wanted < startOf(decoder.current);
    // Skipping to a key frame on the way is faster than decoding everything before it.
    const bool farAhead = decoder.next && key->timestamp > startOf(decoder.next);
    if (back || farAhead) {
        decoder.startFrom(*key);
        // The table of an MP4 file has the time of decoding, which may be earlier than that of showing.
        while (key != index.keyFrames.begin() && (!decoder.current || startOf(decoder.current) > wanted))
            decoder.startFrom(*--key);
    }
    while (decoder.next && startOf(decoder.next) <= wanted) {
        decoder.current = std::move(decoder.next);
        decoder.next = decoder.decodeNext();
    }
    if (!decoder.current)
        return std::nullopt;
    return Picture{
        .timeUs = av_rescale_q(startOf(decoder.current) - index.startTimestamp, unit, AV_TIME_BASE_Q),
        .frame = pictureOf(*decoder.current)};
}

} // namespace video
