// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <QString>
#include <QVideoFrame>

#include <memory>

namespace video {

struct Deleter {
    void operator()(AVFormatContext *format) const { avformat_close_input(&format); }
    void operator()(AVCodecContext *codec) const { avcodec_free_context(&codec); }
    void operator()(AVPacket *packet) const { av_packet_free(&packet); }
    void operator()(AVFrame *frame) const { av_frame_free(&frame); }
};
using FormatPtr = std::unique_ptr<AVFormatContext, Deleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, Deleter>;
using PacketPtr = std::unique_ptr<AVPacket, Deleter>;
using FramePtr = std::unique_ptr<AVFrame, Deleter>;

struct OpenedFile {
    FormatPtr format;
    AVStream *video = nullptr; // belongs to the format
    QString errorText;         // empty on success
};

[[nodiscard]] OpenedFile openFile(const QString &path);

enum class DecoderUse {
    File,
    Live, // the picture on the screen must not wait for the next ones
};

// Leaves the error empty on success.
[[nodiscard]] CodecPtr openDecoder(const AVStream &stream, DecoderUse use, QString &errorText);

// Whether Qt can show pictures of this kind.
[[nodiscard]] bool isShowable(const AVFrame &frame);
// Uses the memory of the decoded picture, without a copy.
[[nodiscard]] QVideoFrame pictureOf(const AVFrame &frame);

} // namespace video
