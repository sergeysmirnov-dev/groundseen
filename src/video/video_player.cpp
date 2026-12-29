// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/video_player.h"

#include "video/video_file.h"

#include <cmath>
#include <optional>
#include <utility>

using namespace video;

// All of it runs in the thread of the player.
class VideoPlayer::Worker : public QObject
{
public:
    std::optional<VideoFile> file;
    std::int64_t shownUs = -1; // the picture the player already has
};

VideoPlayer::VideoPlayer(QObject *parent) : QObject(parent), m_worker(new Worker)
{
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.setObjectName(QStringLiteral("VideoPlayer"));
    m_thread.start();
}

VideoPlayer::~VideoPlayer()
{
    m_stopped = true;
    m_thread.quit();
    m_thread.wait();
}

void VideoPlayer::setSource(const QUrl &source)
{
    if (m_source != source)
        open(source, nullptr);
}

void VideoPlayer::open(const QUrl &source, std::shared_ptr<const VideoIndex> index)
{
    const bool changed = m_source != source;
    m_source = source;
    close();
    const int request = ++m_request;
    m_loading = !source.isEmpty();
    if (m_loading) {
        const QString path = source.isLocalFile() ? source.toLocalFile() : source.toString();
        QMetaObject::invokeMethod(m_worker, [this, path, index, request]() mutable {
            m_worker->file.reset();
            m_worker->shownUs = -1;
            const auto isWanted = [this, request] { return !m_stopped && m_request == request; };
            if (!index) {
                index = readVideoIndex(path, [&](double part) {
                    QMetaObject::invokeMethod(this, [this, part, request] {
                        if (m_request != request)
                            return;
                        m_progress = part;
                        emit progressChanged();
                    });
                    return isWanted();
                });
            }
            if (!isWanted())
                return;
            m_worker->file.emplace(path, index);
            QMetaObject::invokeMethod(this, [this, index, request, error = m_worker->file->errorText()] {
                if (m_request != request)
                    return;
                m_loading = false;
                m_errorText = error;
                if (error.isEmpty())
                    m_index = index;
                emit stateChanged();
                askForPicture();
            });
        });
    }
    if (changed)
        emit sourceChanged();
    emit stateChanged();
}

void VideoPlayer::setIndex(std::shared_ptr<const VideoIndex> index)
{
    if (!m_index || !index)
        return;
    m_index = index;
    QMetaObject::invokeMethod(m_worker, [this, index = std::move(index), request = m_request.load()] {
        if (m_request == request && m_worker->file)
            m_worker->file->setIndex(index);
    });
    emit stateChanged();
}

void VideoPlayer::show(const QVideoFrame &picture, double timeS)
{
    m_shownFromOutside = true;
    m_timeMoved = false;
    if (m_timeS != timeS) {
        m_timeS = timeS;
        emit timeChanged();
    }
    takePicture(picture, timeS);
}

void VideoPlayer::close()
{
    m_shownFromOutside = false;
    m_index.reset();
    m_errorText.clear();
    m_asked = false;
    m_timeMoved = false;
    m_progress = 0;
    emit progressChanged();
    takePicture({}, 0);
}

void VideoPlayer::setTimeS(double timeS)
{
    if ((m_timeS == timeS && !m_shownFromOutside) || !std::isfinite(timeS))
        return;
    m_timeS = timeS;
    emit timeChanged();
    askForPicture();
}

void VideoPlayer::setVideoSink(QVideoSink *sink)
{
    if (m_sink == sink)
        return;
    m_sink = sink;
    if (m_sink)
        m_sink->setVideoFrame(m_picture);
    emit videoSinkChanged();
}

double VideoPlayer::durationS() const
{
    return m_index ? double(m_index->durationUs) / 1e6 : 0;
}

void VideoPlayer::askForPicture()
{
    if (!m_index)
        return;
    // One request at a time. During a fast drag only the latest moment matters.
    m_timeMoved = m_asked;
    if (m_asked)
        return;
    m_asked = true;
    const std::int64_t timeUs = std::llround(m_timeS * 1e6);
    const bool replaced = std::exchange(m_shownFromOutside, false);
    QMetaObject::invokeMethod(m_worker, [this, timeUs, replaced, request = m_request.load()] {
        if (m_stopped || m_request != request || !m_worker->file)
            return;
        std::optional<Picture> picture = m_worker->file->pictureAt(timeUs);
        const bool isNew = picture && (replaced || picture->timeUs != m_worker->shownUs);
        if (isNew)
            m_worker->shownUs = picture->timeUs;
        QMetaObject::invokeMethod(this, [this, request, isNew, picture = std::move(picture)] {
            if (m_request != request)
                return;
            m_asked = false;
            if (isNew && !m_shownFromOutside)
                takePicture(picture->frame, double(picture->timeUs) / 1e6);
            if (m_timeMoved)
                askForPicture();
        });
    });
}

void VideoPlayer::takePicture(const QVideoFrame &picture, double timeS)
{
    m_picture = picture;
    m_pictureTimeS = timeS;
    if (m_sink)
        m_sink->setVideoFrame(picture);
    emit pictureChanged();
}
