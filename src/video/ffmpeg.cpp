// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/ffmpeg.h"

#include <QAbstractVideoBuffer>
#include <QCoreApplication>
#include <QVideoFrameFormat>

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

CodecPtr openDecoder(const AVStream &stream, DecoderUse use, QString &errorText)
{
    const AVCodec *decoder = avcodec_find_decoder(stream.codecpar->codec_id);
    CodecPtr codec(avcodec_alloc_context3(decoder));
    codec->thread_count = 0; // as many as there are processor cores
    if (use == DecoderUse::Live) {
        // Threads that work on different pictures would hold each of them back.
        codec->thread_type = FF_THREAD_SLICE;
        codec->flags |= AV_CODEC_FLAG_LOW_DELAY;
    }
    if (!decoder || avcodec_parameters_to_context(codec.get(), stream.codecpar) < 0
        || avcodec_open2(codec.get(), decoder, nullptr) < 0) {
        errorText = QCoreApplication::translate("VideoFile", "This kind of video compression is not supported: %1")
                        .arg(QString::fromLatin1(avcodec_get_name(stream.codecpar->codec_id)));
    } else if (use == DecoderUse::File && pixelFormatOf(codec->pix_fmt) == QVideoFrameFormat::Format_Invalid) {
        errorText = QCoreApplication::translate("VideoFile", "The colors of this video are stored in a way that is not supported.");
    }
    return codec;
}

bool isShowable(const AVFrame &frame)
{
    return pixelFormatOf(frame.format) != QVideoFrameFormat::Format_Invalid;
}

QVideoFrame pictureOf(const AVFrame &frame)
{
    return QVideoFrame(std::make_unique<PictureBuffer>(frame));
}

} // namespace video
