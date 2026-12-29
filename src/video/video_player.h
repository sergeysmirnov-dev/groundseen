// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "video/video_index.h"

#include <QObject>
#include <QPointer>
#include <QSize>
#include <QThread>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <memory>

// Shows the picture of a file that belongs to the given moment. It has no clock of its own: whoever
// moves the time plays the video, forward or backward, at any speed. Files are read and decoded
// in another thread. When that takes too long, pictures are left out and the time stays right.
class VideoPlayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    // From the first picture of the file.
    Q_PROPERTY(double timeS READ timeS WRITE setTimeS NOTIFY timeChanged)
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)

    Q_PROPERTY(bool loading READ isLoading NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged) // of loading, from 0 to 1
    Q_PROPERTY(bool loaded READ isLoaded NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(double durationS READ durationS NOTIFY stateChanged)

    // The picture on the screen.
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY pictureChanged)
    Q_PROPERTY(double pictureTimeS READ pictureTimeS NOTIFY pictureChanged)

public:
    explicit VideoPlayer(QObject *parent = nullptr);
    ~VideoPlayer() override;

    // The same as setting the source, but does not read the whole file again.
    void open(const QUrl &source, std::shared_ptr<const video::VideoIndex> index);
    // The file has grown since it was opened.
    void setIndex(std::shared_ptr<const video::VideoIndex> index);
    // Shows a picture of this file that came from somewhere else, such as from the camera that is
    // still recording it.
    void show(const QVideoFrame &picture, double timeS);

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    double timeS() const { return m_timeS; }
    void setTimeS(double timeS);
    QVideoSink *videoSink() const { return m_sink; }
    void setVideoSink(QVideoSink *sink);

    bool isLoading() const { return m_loading; }
    double progress() const { return m_progress; }
    bool isLoaded() const { return m_index != nullptr; }
    QString errorText() const { return m_errorText; }
    double durationS() const;
    QSize pictureSize() const { return m_picture.size(); }
    double pictureTimeS() const { return m_pictureTimeS; }
    QVideoFrame picture() const { return m_picture; }

    // What was read from the file. Nullptr until it is loaded.
    std::shared_ptr<const video::VideoIndex> index() const { return m_index; }

signals:
    void sourceChanged();
    void timeChanged();
    void videoSinkChanged();
    void stateChanged();
    void progressChanged();
    void pictureChanged();

private:
    class Worker;

    void close();
    void askForPicture();
    void takePicture(const QVideoFrame &picture, double timeS);

    QThread m_thread;
    Worker *m_worker = nullptr;      // lives in the thread
    std::atomic_int m_request = 0;   // number of the file that is wanted now
    std::atomic_bool m_stopped = false;

    QUrl m_source;
    double m_timeS = 0;
    QPointer<QVideoSink> m_sink;
    bool m_loading = false;
    double m_progress = 0;
    QString m_errorText;
    std::shared_ptr<const video::VideoIndex> m_index;
    bool m_asked = false;       // the worker is looking for a picture
    bool m_timeMoved = false;   // and the time has changed since then
    bool m_shownFromOutside = false;
    QVideoFrame m_picture;
    double m_pictureTimeS = 0;
};
