// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_notes.h"
#include "models/timeline_items.h"
#include "models/track_colors.h"
#include "video/live_video.h"
#include "video/video_index.h"
#include "video/video_player.h"

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QStringList>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <limits>
#include <memory>

// The videos of the open flight: a camera often cuts one flight into several files. This class puts
// them on the time line of the flight and shows the one that belongs to the time cursor. Which files
// they are and how they were moved by hand is kept in the notes of the flight.
class FlightVideo : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightNotes *notes READ notes WRITE setNotes NOTIFY notesChanged REQUIRED)
    Q_PROPERTY(VideoPlayer *player READ player WRITE setPlayer NOTIFY playerChanged REQUIRED)

    // Its recordings become videos of the flight that is live.
    Q_PROPERTY(LiveVideo *camera READ camera WRITE setCamera NOTIFY cameraChanged)

    // File names of all videos.
    Q_PROPERTY(QStringList names READ names NOTIFY currentChanged)
    // The one in the player, -1 without videos. Choosing one moves the time cursor into it.
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    // Parts of the flight that have a video, one for each file.
    Q_PROPERTY(QList<TimelineSpan> spans READ spans NOTIFY videoChanged)
    // The way of the drone during these parts.
    Q_PROPERTY(QList<TrackPieceItem> tracks READ tracks NOTIFY videoChanged)
    // Of the first video that has been read.
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY videoChanged)

    // The rest is about the current video. Its name is empty when there is none.
    Q_PROPERTY(QString name READ name NOTIFY currentChanged)
    // The time of the first and of the last picture in the flight.
    Q_PROPERTY(double startS READ startS WRITE setStartS NOTIFY videoChanged)
    Q_PROPERTY(double endS READ endS NOTIFY videoChanged)
    // The flight was read from this video.
    Q_PROPERTY(bool own READ isOwn NOTIFY videoChanged)
    Q_PROPERTY(Alignment alignment READ alignment NOTIFY videoChanged)
    Q_PROPERTY(bool reading READ isReading NOTIFY videoChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged) // of reading, from 0 to 1
    Q_PROPERTY(QString errorText READ errorText NOTIFY videoChanged)
    // The current video is still growing.
    Q_PROPERTY(bool recording READ isRecording NOTIFY videoChanged)
    // The player shows what the camera sees now and not the file.
    Q_PROPERTY(bool live READ isLive NOTIFY cursorChanged)
    // There is a picture for the time cursor.
    Q_PROPERTY(bool atCursor READ isAtCursor NOTIFY cursorChanged)

public:
    // Where the start time comes from.
    enum Alignment {
        Unknown,       // nothing fits, so the video begins together with the flight
        FromTelemetry, // the video has telemetry with the same clock
        FromFile,      // the file says when it was made
        FromArrival,   // this program recorded it and knows when it came
        ByHand,
    };
    Q_ENUM(Alignment)

    explicit FlightVideo(QObject *parent = nullptr);
    ~FlightVideo() override;

    // Adds a video and makes it the current one.
    Q_INVOKABLE void open(const QUrl &file);
    // Removes the current one. A flight that was read from its video keeps it.
    Q_INVOKABLE void close();
    // Forgets the time that was set by hand.
    Q_INVOKABLE void alignAgain();

    FlightNotes *notes() const { return m_notes; }
    void setNotes(FlightNotes *notes);
    VideoPlayer *player() const { return m_player; }
    void setPlayer(VideoPlayer *player);
    LiveVideo *camera() const { return m_camera; }
    void setCamera(LiveVideo *camera);

    QStringList names() const;
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    // The videos that have been read, for those who want their pictures.
    struct Ready {
        QString path;
        std::shared_ptr<const video::VideoIndex> index;
        double startS = 0;
        bool growing = false; // still being recorded
        bool fromArrival = false; // the start is not exact
    };
    QList<Ready> readyVideos() const;
    QString currentPath() const { return current().path; }
    QList<TimelineSpan> spans() const;
    QList<TrackPieceItem> tracks() const;
    QSize pictureSize() const;

    QString name() const { return names().value(m_current); }
    double startS() const { return current().startS; }
    void setStartS(double startS);
    double endS() const { return current().endS; }
    bool isOwn() const { return current().own; }
    Alignment alignment() const { return current().alignment; }
    bool isReading() const { return m_current >= 0 && !current().index; }
    double progress() const;
    QString errorText() const;
    bool isRecording() const { return current().growing; }
    bool isLive() const { return m_live; }
    bool isAtCursor() const { return m_atCursor; }

signals:
    void notesChanged();
    void playerChanged();
    void cameraChanged();
    void currentChanged();
    void videoChanged();
    void progressChanged();
    void cursorChanged();
    // The camera is on the screen now. The time is that of the current video.
    void livePicture(const QVideoFrame &picture, double timeS);

private:
    using Index = std::shared_ptr<const video::VideoIndex>;

    struct Entry {
        QString path;
        bool own = false;
        double byHandS = std::numeric_limits<double>::quiet_NaN();
        Index index; // nullptr until the file has been read
        double startS = 0; // before the reading, and without the file, as it was the last time
        double endS = 0;
        Alignment alignment = Unknown;
        std::int64_t recordedUs = 0; // Unix time, for a video that this program recorded
        bool growing = false;

        bool isReady() const { return index && index->errorText.isEmpty(); }
        bool covers(double timeS) const;
    };

    FlightReplay *flight() const { return m_notes ? m_notes->flight() : nullptr; }
    const Entry &current() const;
    // Takes the list of videos from the notes.
    void follow();
    void followLiveFlight();
    void readNext();
    void finishReading();
    void align(Entry &entry) const;
    void saveSpans();
    void change(const QString &path, double byHandS);
    void showCurrent();
    void followCursor();
    void movePlayer();
    void takeRecording(const LiveVideo::Recording &recording);
    void showLive(const QVideoFrame &picture, double timeS);

    QPointer<FlightNotes> m_notes;
    QPointer<VideoPlayer> m_player;
    QPointer<LiveVideo> m_camera;
    QList<Entry> m_videos;
    int m_current = -1;
    QString m_readingPath; // one file at a time, empty when there is nothing to read
    QFutureWatcher<Index> m_watcher;
    bool m_atCursor = false;
    bool m_live = false;
};
