// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_video.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// Whether the disk has room for the recordings. An hour of video takes gigabytes, and the operator has to
// know about it while there is still time to do something.
class RecordingSpace : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged REQUIRED)
    Q_PROPERTY(QUrl folderUrl READ folderUrl NOTIFY folderChanged)
    // Its growing recording tells how fast the disk is filled.
    Q_PROPERTY(FlightVideo *video MEMBER m_video NOTIFY videoChanged)
    // Looks at the disk again and again.
    Q_PROPERTY(bool watching READ isWatching WRITE setWatching NOTIFY watchingChanged)

    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(double freeGb READ freeGb NOTIFY changed)
    // What the recordings in the folder take.
    Q_PROPERTY(double usedGb READ usedGb NOTIFY changed)
    // Until the video is not recorded any more, or -1 when nothing is being recorded.
    Q_PROPERTY(int minutesLeft READ minutesLeft NOTIFY changed)

public:
    enum State {
        Enough,
        Low, // for less than half an hour
        Full, // the video is not recorded, only the flight
    };
    Q_ENUM(State)

    explicit RecordingSpace(QObject *parent = nullptr);

    Q_INVOKABLE void refresh();
    static State stateOf(qint64 freeBytes, int minutesLeft);

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    QUrl folderUrl() const { return QUrl::fromLocalFile(m_folder); }
    bool isWatching() const { return m_timer.isActive(); }
    void setWatching(bool watching);
    State state() const { return m_state; }
    double freeGb() const { return double(m_freeBytes) / 1e9; }
    double usedGb() const { return double(m_usedBytes) / 1e9; }
    int minutesLeft() const { return m_minutesLeft; }

signals:
    void folderChanged();
    void videoChanged();
    void watchingChanged();
    void changed();

private:
    int minutesFor(qint64 bytes) const;

    QString m_folder;
    QPointer<FlightVideo> m_video;
    QTimer m_timer;
    State m_state = Enough;
    qint64 m_freeBytes = 0;
    qint64 m_usedBytes = 0;
    int m_minutesLeft = -1;
};
