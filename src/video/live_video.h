// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "video/video_index.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVideoFrame>
#include <QtQml/qqmlregistration.h>

#include <cstdint>
#include <memory>

class QThread;

// Video of a camera that is on now. Shows every picture as soon as it is there and writes the stream
// into a file, which can be watched from the beginning while it grows. After a break it connects again
// and begins another file. Receives and decodes in a thread of its own.
class LiveVideo : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Such as rtsp://192.168.0.10:554/stream.
    Q_PROPERTY(QString address MEMBER m_address NOTIFY addressChanged)
    // The video is recorded there.
    Q_PROPERTY(QString folder MEMBER m_folder NOTIFY folderChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY stateChanged)
    // Why there is no picture, or why it is not recorded. May contain nothing from the address, where a
    // password can be.
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)

    // The last picture is still on the screen, but nothing new comes.
    Q_PROPERTY(bool frozen READ isFrozen NOTIFY frozenChanged)

public:
    enum State {
        Off,
        Connecting,
        Playing,
        Waiting, // before it tries again
    };
    Q_ENUM(State)

    // With less room on the disk nothing is recorded: the computer needs some for itself.
    static constexpr qint64 leastFreeBytes = 2'000'000'000;

    struct Recording {
        QString path;
        // When the first picture came, Unix time. It gets better while the stream goes on.
        std::int64_t startUs = 0;
        std::shared_ptr<const video::VideoIndex> index; // what is in the file by now
        bool finished = false;
    };

    explicit LiveVideo(QObject *parent = nullptr);
    ~LiveVideo() override;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE static bool isAddress(const QString &text);

    State state() const { return m_state; }
    bool isActive() const { return m_state != Off; }
    QString errorText() const { return m_errorText; }
    bool isFrozen() const { return m_frozen; }

signals:
    void addressChanged();
    void folderChanged();
    void stateChanged();
    void frozenChanged();
    // If the program cannot keep up, pictures are left out. The time is that of the recording.
    void pictureReceived(const QVideoFrame &picture, double timeS);
    // For every new file, about once a second while it grows, and at its end.
    void recordingChanged(const LiveVideo::Recording &recording);

private:
    class Receiver;

    void setState(State state, const QString &errorText);
    void setFrozen(bool frozen);

    QString m_address;
    QString m_folder;
    State m_state = Off;
    QString m_errorText;
    bool m_frozen = false;
    QTimer m_silence; // since the last picture
    std::shared_ptr<Receiver> m_receiver; // the one that is wanted now
    // A stopped one still finishes its file.
    QList<std::pair<std::shared_ptr<Receiver>, QThread *>> m_threads;
};
