// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/video_file.h"

#include "video/ffmpeg.h"

#include <QAbstractVideoBuffer>
#include <QCoreApplication>
#include <QVideoFrameFormat>

#include <algorithm>
#include <array>
#include <utility>

namespace video {

namespace {

QVideoFrameFormat::PixelFormat pixelFormatOf(int format)
{
    switch (format) {
    case AV_PIX_FMT_YUV420P:
    case AV_PIX_FMT_YUVJ420P:
        return QVideoFrameFormat::Format_YUV420P;
    case AV_PIX_FMT_YUV422P:
    case AV_PIX_FMT_YUVJ422P:
        return QVideoFrameFormat::Format_YUV422P;
    case AV_PIX_FMT_YUV420P10LE:
        return QVideoFrameFormat::Format_YUV420P10;
    case AV_PIX_FMT_NV12:
        return QVideoFrameFormat::Format_NV12;
    case AV_PIX_FMT_P010LE:
        return QVideoFrameFormat::Format_P010;
    default:
        return QVideoFrameFormat::Format_Invalid;
    }
}

QVideoFrameFormat::ColorSpace colorSpaceOf(const AVFrame &frame)
{
    switch (frame.colorspace) {
    case AVCOL_SPC_BT709:
        return QVideoFrameFormat::ColorSpace_BT709;
    case AVCOL_SPC_BT470BG:
    case AVCOL_SPC_SMPTE170M:
        return QVideoFrameFormat::ColorSpace_BT601;
    case AVCOL_SPC_BT2020_NCL:
    case AVCOL_SPC_BT2020_CL:
        return QVideoFrameFormat::ColorSpace_BT2020;
    default:
        return QVideoFrameFormat::ColorSpace_Undefined; // Qt decides by the size, as players do
    }
}

// Lets Qt read the decoded picture where it is, without a copy.
class PictureBuffer : public QAbstractVideoBuffer
{
public:
    explicit PictureBuffer(const AVFrame &frame) : m_frame(av_frame_clone(&frame)) {}

    QVideoFrameFormat format() const override
    {
        QVideoFrameFormat format({m_frame->width, m_frame->height}, pixelFormatOf(m_frame->format));
        format.setColorSpace(colorSpaceOf(*m_frame));
        const bool full = m_frame->color_range == AVCOL_RANGE_JPEG || m_frame->format == AV_PIX_FMT_YUVJ420P
            || m_frame->format == AV_PIX_FMT_YUVJ422P;
        format.setColorRange(full ? QVideoFrameFormat::ColorRange_Full : QVideoFrameFormat::ColorRange_Video);
        return format;
    }

    MapData map(QVideoFrame::MapMode) override
    {
        const bool twoPlanes = m_frame->format == AV_PIX_FMT_NV12 || m_frame->format == AV_PIX_FMT_P010LE;
        const bool fullHeight = m_frame->format == AV_PIX_FMT_YUV422P || m_frame->format == AV_PIX_FMT_YUVJ422P;
        MapData data;
        data.planeCount = twoPlanes ? 2 : 3;
        for (int plane = 0; plane < data.planeCount; ++plane) {
            const int rows = plane == 0 || fullHeight ? m_frame->height : (m_frame->height + 1) / 2;
            data.bytesPerLine[plane] = m_frame->linesize[plane];
            data.data[plane] = m_frame->data[plane];
            data.dataSize[plane] = m_frame->linesize[plane] * rows;
        }
        return data;
    }

private:
    FramePtr m_frame;
};

} // namespace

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

    const AVCodec *decoder = avcodec_find_decoder(file.video->codecpar->codec_id);
    codec.reset(avcodec_alloc_context3(decoder));
    codec->thread_count = 0; // as many as there are processor cores
    if (!decoder || avcodec_parameters_to_context(codec.get(), file.video->codecpar) < 0
        || avcodec_open2(codec.get(), decoder, nullptr) < 0) {
        errorText = QCoreApplication::translate("VideoFile", "This kind of video compression is not supported: %1")
                        .arg(QString::fromLatin1(avcodec_get_name(file.video->codecpar->codec_id)));
    } else if (pixelFormatOf(codec->pix_fmt) == QVideoFrameFormat::Format_Invalid) {
        errorText = QCoreApplication::translate("VideoFile", "The colors of this video are stored in a way that is not supported.");
    }
}

FramePtr VideoFile::Decoder::decodeNext()
{
    FramePtr frame(av_frame_alloc());
    for (;;) {
        const int result = avcodec_receive_frame(codec.get(), frame.get());
        if (result == 0) {
            // A damaged stream may change its format in the middle.
            if (frame->best_effort_timestamp != AV_NOPTS_VALUE
                && pixelFormatOf(frame->format) != QVideoFrameFormat::Format_Invalid)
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
        .frame = QVideoFrame(std::make_unique<PictureBuffer>(*decoder.current))};
}

} // namespace video
