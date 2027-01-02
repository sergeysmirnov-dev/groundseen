// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_video.h"

#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

// Remembers which parts of the videos were played on the screen. A place that was filmed but that nobody
// has looked at is still a gap in a search.
class WatchedVideo : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightVideo *video READ video WRITE setVideo NOTIFY videoChanged REQUIRED)
    // The picture can be seen: the window and the panel are open.
    Q_PROPERTY(bool onScreen MEMBER m_onScreen NOTIFY onScreenChanged)
    // The watched parts of all videos on the time line of the flight.
    Q_PROPERTY(QList<TimelineSpan> spans READ spans NOTIFY changed)
    // Where the part begins that is being watched now and is not among them yet, or NaN. It goes on until
    // the time cursor.
    Q_PROPERTY(double newestStartS READ newestStartS NOTIFY changed)
    // Of the current video, from 0 to 1.
    Q_PROPERTY(double part READ part NOTIFY changed)
    // Something of any video was watched.
    Q_PROPERTY(bool any READ any NOTIFY changed)

public:
    // Faster than this nobody finds a person in a picture.
    static constexpr double kFastestSpeed = 2;

    using QObject::QObject;

    // Moves the time cursor to the next part of the current video that nobody has watched.
    Q_INVOKABLE void showNext();
    // The current video counts as never watched.
    Q_INVOKABLE void clear();
    Q_INVOKABLE void clearAll();

    FlightVideo *video() const { return m_video; }
    void setVideo(FlightVideo *video);

    QList<TimelineSpan> spans() const;
    double newestStartS() const;
    double part() const;
    bool any() const { return notes() && !notes()->watched().isEmpty(); }

signals:
    void videoChanged();
    void onScreenChanged();
    void changed();

private:
    FlightNotes *notes() const { return m_video ? m_video->notes() : nullptr; }
    FlightReplay *flight() const { return notes() ? notes()->flight() : nullptr; }
    std::vector<groundseen::TimeRange> rangesOf(const QString &path) const;
    // Of the current video, also counting what is being watched now. In the time of the video.
    std::vector<groundseen::TimeRange> gaps() const;
    void follow();
    void takeMoment();
    void save();
    void forget();

    QPointer<FlightVideo> m_video;
    bool m_onScreen = true;
    // What is being watched now and not yet in the notes, in the time of the video.
    QString m_path;
    double m_startS = 0; // of the video in the flight
    groundseen::TimeRange m_range;
};
