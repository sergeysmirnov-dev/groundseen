// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video_writer.h"

#include "video/ffmpeg.h"

extern "C" {
#include <libavutil/opt.h>
}

#include <algorithm>
#include <cstring>

using namespace video;

struct VideoWriter::Encoder {
    AVFormatContext *format = nullptr;
    CodecPtr codec;
    PacketPtr packet{av_packet_alloc()};
    FramePtr frame{av_frame_alloc()};
    AVStream *pictures = nullptr;
    AVStream *klv = nullptr;
    std::int64_t pictureCount = 0;
    bool ready = false;

    bool open(const QString &path, const Settings &settings);
    bool encode(const AVFrame *picture);
};

bool VideoWriter::Encoder::open(const QString &path, const Settings &settings)
{
    const QByteArray name = path.toUtf8();
    if (avformat_alloc_output_context2(&format, nullptr, nullptr, name.constData()) < 0)
        return false;
    const AVCodec *encoder = avcodec_find_encoder_by_name(settings.encoder.toLatin1().constData());
    if (!encoder)
        return false;
    codec.reset(avcodec_alloc_context3(encoder));
    codec->width = settings.size.width();
    codec->height = settings.size.height();
    codec->pix_fmt = settings.encoder.endsWith(QLatin1String("_mf")) ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P;
    codec->time_base = {1, settings.framesPerSecond};
    codec->framerate = {settings.framesPerSecond, 1};
    codec->gop_size = settings.keyFrameEvery;
    codec->max_b_frames = settings.bFrames;
    codec->bit_rate = settings.bitsPerSecond;
    codec->colorspace = AVCOL_SPC_BT709;
    codec->color_range = AVCOL_RANGE_MPEG;
    if (format->oformat->flags & AVFMT_GLOBALHEADER)
        codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (avcodec_open2(codec.get(), encoder, nullptr) < 0)
        return false;

    pictures = avformat_new_stream(format, nullptr);
    pictures->time_base = codec->time_base;
    pictures->avg_frame_rate = codec->framerate;
    if (avcodec_parameters_from_context(pictures->codecpar, codec.get()) < 0)
        return false;
    if (settings.withKlv) {
        klv = avformat_new_stream(format, nullptr);
        klv->codecpar->codec_type = AVMEDIA_TYPE_DATA;
        klv->codecpar->codec_id = AV_CODEC_ID_SMPTE_KLV;
        klv->time_base = codec->time_base;
    }

    if (!settings.creationTime.isEmpty())
        av_dict_set(&format->metadata, "creation_time", settings.creationTime.constData(), 0);

    frame->format = codec->pix_fmt;
    frame->width = codec->width;
    frame->height = codec->height;
    ready = av_frame_get_buffer(frame.get(), 0) >= 0 && avio_open(&format->pb, name.constData(), AVIO_FLAG_WRITE) >= 0
        && avformat_write_header(format, nullptr) >= 0;
    return ready;
}

bool VideoWriter::Encoder::encode(const AVFrame *picture)
{
    if (avcodec_send_frame(codec.get(), picture) < 0)
        return false;
    while (avcodec_receive_packet(codec.get(), packet.get()) == 0) {
        av_packet_rescale_ts(packet.get(), codec->time_base, pictures->time_base);
        packet->stream_index = pictures->index;
        if (av_interleaved_write_frame(format, packet.get()) < 0)
            return false;
    }
    return true;
}

VideoWriter::VideoWriter(const QString &path, const Settings &settings) : m_encoder(std::make_unique<Encoder>())
{
    m_encoder->open(path, settings);
}

VideoWriter::~VideoWriter()
{
    if (m_encoder->ready) {
        m_encoder->encode(nullptr);
        av_write_trailer(m_encoder->format);
    }
    if (m_encoder->format) {
        avio_closep(&m_encoder->format->pb);
        avformat_free_context(m_encoder->format);
    }
}

bool VideoWriter::isOpen() const
{
    return m_encoder->ready;
}

bool VideoWriter::addPicture(const QImage &picture)
{
    AVFrame &frame = *m_encoder->frame;
    if (!m_encoder->ready || picture.size() != QSize(frame.width, frame.height)
        || av_frame_make_writable(&frame) < 0)
        return false;

    // BT.709 in whole numbers, 16 to 235.
    const QImage rgb = picture.convertToFormat(QImage::Format_RGB32);
    const bool twoPlanes = frame.format == AV_PIX_FMT_NV12;
    for (int row = 0; row < frame.height; ++row) {
        const QRgb *pixels = reinterpret_cast<const QRgb *>(rgb.constScanLine(row));
        std::uint8_t *luma = frame.data[0] + row * frame.linesize[0];
        for (int column = 0; column < frame.width; ++column) {
            const QRgb pixel = pixels[column];
            luma[column] = std::uint8_t(16 + (47 * qRed(pixel) + 157 * qGreen(pixel) + 16 * qBlue(pixel) + 128) / 256);
        }
        if (row % 2 != 0)
            continue;
        std::uint8_t *blue = frame.data[1] + row / 2 * frame.linesize[1];
        std::uint8_t *red = twoPlanes ? blue + 1 : frame.data[2] + row / 2 * frame.linesize[2];
        for (int column = 0; column < frame.width; column += 2) {
            const QRgb pixel = pixels[column];
            const int place = twoPlanes ? column : column / 2;
            blue[place] = std::uint8_t(
                128 + (-26 * qRed(pixel) - 87 * qGreen(pixel) + 112 * qBlue(pixel)) / 256);
            red[place] = std::uint8_t(
                128 + (112 * qRed(pixel) - 102 * qGreen(pixel) - 10 * qBlue(pixel)) / 256);
        }
    }
    frame.pts = m_encoder->pictureCount++;
    return m_encoder->encode(&frame);
}

bool VideoWriter::addKlv(const QByteArray &bytes)
{
    Encoder &encoder = *m_encoder;
    if (!encoder.ready || !encoder.klv || av_new_packet(encoder.packet.get(), int(bytes.size())) < 0)
        return false;
    std::memcpy(encoder.packet->data, bytes.constData(), std::size_t(bytes.size()));
    encoder.packet->stream_index = encoder.klv->index;
    encoder.packet->pts = encoder.packet->dts = encoder.pictureCount;
    av_packet_rescale_ts(encoder.packet.get(), encoder.codec->time_base, encoder.klv->time_base);
    return av_interleaved_write_frame(encoder.format, encoder.packet.get()) >= 0;
}
