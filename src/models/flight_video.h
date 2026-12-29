// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_notes.h"
#include "models/timeline_items.h"
#include "video/video_player.h"

#include <QObject>
#include <QPointer>
#include <QSize>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// The video of the open flight. It puts the file on the time line of the flight and moves the
// player together with the time cursor. Which file it is and how it was moved by hand is kept in
// the notes of the flight.
class FlightVideo : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightNotes *notes READ notes WRITE setNotes NOTIFY notesChanged REQUIRED)
    Q_PROPERTY(VideoPlayer *player READ player WRITE setPlayer NOTIFY playerChanged REQUIRED)

    // Empty when the flight has no video.
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    // The time of the first and of the last picture in the flight.
    Q_PROPERTY(double startS READ startS WRITE setStartS NOTIFY videoChanged)
    Q_PROPERTY(double endS READ endS NOTIFY videoChanged)
    // The same as a row for the time line, without the parts before and after the flight.
    Q_PROPERTY(QList<TimelineSpan> spans READ spans NOTIFY videoChanged)
    // Empty until the video has been read.
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY videoChanged)
    // The flight was read from this video.
    Q_PROPERTY(bool own READ isOwn NOTIFY videoChanged)
    Q_PROPERTY(Alignment alignment READ alignment NOTIFY videoChanged)
    // There is a picture for the time cursor.
    Q_PROPERTY(bool atCursor READ isAtCursor NOTIFY cursorChanged)

public:
    // Where the start time comes from.
    enum Alignment {
        Unknown,       // nothing fits, so the video begins together with the flight
        FromTelemetry, // the video has telemetry with the same clock
        FromFile,      // the file says when it was made
        ByHand,
    };
    Q_ENUM(Alignment)

    explicit FlightVideo(QObject *parent = nullptr);

    Q_INVOKABLE void open(const QUrl &file);
    // A flight that was read from its video keeps it.
    Q_INVOKABLE void close();
    // Forgets the time that was set by hand.
    Q_INVOKABLE void alignAgain();

    FlightNotes *notes() const { return m_notes; }
    void setNotes(FlightNotes *notes);
    VideoPlayer *player() const { return m_player; }
    void setPlayer(VideoPlayer *player);

    QString name() const { return m_player ? m_player->source().fileName() : QString(); }
    double startS() const { return m_startS; }
    void setStartS(double startS);
    double endS() const;
    QList<TimelineSpan> spans() const;
    QSize pictureSize() const;
    bool isOwn() const;
    Alignment alignment() const { return m_alignment; }
    bool isAtCursor() const { return m_atCursor; }

signals:
    void notesChanged();
    void playerChanged();
    void nameChanged();
    void videoChanged();
    void cursorChanged();

private:
    FlightReplay *flight() const { return m_notes ? m_notes->flight() : nullptr; }
    void follow();
    void align();
    void movePlayer();

    QPointer<FlightNotes> m_notes;
    QPointer<VideoPlayer> m_player;
    double m_startS = 0;
    Alignment m_alignment = Unknown;
    bool m_atCursor = false;
};
