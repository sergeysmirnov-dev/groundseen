// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/coverage_items.h"
#include "models/flight_replay.h"

#include <QGeoCoordinate>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <cstdint>
#include <limits>
#include <vector>

// What the user added to a flight. It is saved after every change in the data folder of the
// program and comes back when the same recording is opened again, even under another name.
class FlightNotes : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    // Corners of the area to check, empty when there is none.
    Q_PROPERTY(QList<QGeoCoordinate> site READ site WRITE setSite NOTIFY siteChanged)
    Q_PROPERTY(CameraDirection cameraDirection READ cameraDirection WRITE setCameraDirection NOTIFY
                   cameraDirectionChanged)
    Q_PROPERTY(Filming filming READ filming WRITE setFilming NOTIFY filmingChanged)
    // Logs of other flights that are counted together with this one.
    Q_PROPERTY(QStringList addedFlights READ addedFlights WRITE setAddedFlights NOTIFY addedFlightsChanged)
    Q_PROPERTY(QList<MarkerItem> markers READ markers NOTIFY markersChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

public:
    // Where the camera looked, according to the user.
    enum CameraDirection {
        NotConfirmed,
        FromLog,
        StraightDown, // a gimbal kept the camera vertical
        FixedDown,    // the camera tilted together with the drone
    };
    Q_ENUM(CameraDirection)

    // What counts as filmed, according to the user.
    enum Filming {
        NotChosen,
        OnlyPhotos,
        WholeFlight,
        OnlyVideo, // the time that has a video
        OnlyWatched, // the part of the video that somebody has looked at, see WatchedVideo
    };
    Q_ENUM(Filming)

    enum MarkerKind {
        Place,  // put on the map by the user
        Person, // found in a video by the program and confirmed by the user
        Clue,   // the same, but a thing
    };
    Q_ENUM(MarkerKind)

    // A video that belongs to the flight, see FlightVideo.
    struct Video {
        QString path;
        double byHandS = std::numeric_limits<double>::quiet_NaN(); // start set by the user
        // What it covers, known without reading the file again. Empty before the first reading.
        double startS = 0;
        double endS = 0;
        // When the first picture came, Unix time. Only for a video that this program recorded.
        std::int64_t recordedUs = 0;
    };

    // The parts of a video that somebody has looked at, in the time of the video.
    struct Watched {
        QString path;
        double startS = 0; // of the video in the flight, as it was the last time
        std::vector<groundseen::TimeRange> ranges;
    };

    // What another flight needs to know about this one.
    struct Camera {
        CameraDirection direction = NotConfirmed;
        Filming filming = NotChosen;
        QList<QGeoCoordinate> site;
        QList<Video> videos;
        QList<Watched> watched;
    };
    static Camera savedCamera(const QString &flightId);

    // Where the notes are kept, empty without an id.
    static QString filePath(const QString &flightId);

    explicit FlightNotes(QObject *parent = nullptr);

    Q_INVOKABLE void addMarker(const QGeoCoordinate &coordinate, double timeS, const QString &name,
                               const QString &note, MarkerKind kind = Place);
    Q_INVOKABLE void changeMarker(int index, const QString &name, const QString &note);
    Q_INVOKABLE void removeMarker(int index);

    // Saved once, unlike the same markers added one by one.
    void addMarkers(const QList<MarkerItem> &markers);

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);

    QList<QGeoCoordinate> site() const { return m_site; }
    void setSite(const QList<QGeoCoordinate> &corners);
    CameraDirection cameraDirection() const { return m_cameraDirection; }
    void setCameraDirection(CameraDirection direction);
    Filming filming() const { return m_filming; }
    void setFilming(Filming filming);
    QStringList addedFlights() const { return m_addedFlights; }
    void setAddedFlights(const QStringList &paths);

    QList<Video> videos() const { return m_videos; }
    void setVideos(const QList<Video> &videos);

    QList<Watched> watched() const { return m_watched; }
    void addWatched(const QString &path, double startS, const groundseen::TimeRange &range);
    void clearWatched(const QString &path);

    QList<MarkerItem> markers() const { return m_markers; } // sorted by time

    QString errorText() const { return m_errorText; }

signals:
    void flightChanged();
    // Another recording was opened and its notes were read.
    void reloaded();
    void siteChanged();
    void cameraDirectionChanged();
    void filmingChanged();
    void addedFlightsChanged();
    void videosChanged();
    void watchedChanged();
    void markersChanged();
    void errorTextChanged();

private:
    QString filePath() const { return filePath(m_flight ? m_flight->flightId() : QString()); }
    void followFlight();
    void load();
    void save();
    void setErrorText(const QString &text);

    QPointer<FlightReplay> m_flight;
    QList<QGeoCoordinate> m_site;
    CameraDirection m_cameraDirection = NotConfirmed;
    Filming m_filming = NotChosen;
    QStringList m_addedFlights;
    QList<Video> m_videos;
    QList<Watched> m_watched;
    QList<MarkerItem> m_markers;
    QString m_errorText;
};
