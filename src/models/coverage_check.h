// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "coverage/camera_track.h"
#include "coverage/coverage_grid.h"
#include "coverage/picture_series.h"
#include "models/added_flights.h"
#include "models/coverage_items.h"
#include "models/flight_notes.h"
#include "models/ground_reader.h"
#include "models/timeline_items.h"

#include <QColor>
#include <QGeoCoordinate>
#include <QList>
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QSize>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

// Shows what the camera saw during a flight: colored cells on the map, gaps in the site and
// the moments when a place was in the frame. The slow part runs in a worker thread.
class CoverageCheck : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightNotes *notes READ notes WRITE setNotes NOTIFY notesChanged REQUIRED)

    Q_PROPERTY(double horizontalFovDeg READ horizontalFovDeg WRITE setHorizontalFovDeg NOTIFY cameraChanged)
    Q_PROPERTY(bool fovFromLog READ fovFromLog WRITE setFovFromLog NOTIFY cameraChanged)
    Q_PROPERTY(int imageWidthPx READ imageWidthPx WRITE setImageWidthPx NOTIFY cameraChanged)
    Q_PROPERTY(int imageHeightPx READ imageHeightPx WRITE setImageHeightPx NOTIFY cameraChanged)
    // Of the video that belongs to the flight. It replaces the entered size, except for photos.
    Q_PROPERTY(QSize videoSize READ videoSize WRITE setVideoSize NOTIFY cameraChanged)
    // The parts of the flight that have a video.
    Q_PROPERTY(QList<TimelineSpan> videoSpans READ videoSpans WRITE setVideoSpans NOTIFY videoSpansChanged)
    // The parts of them that somebody has watched, see WatchedVideo.
    Q_PROPERTY(QList<TimelineSpan> watchedSpans READ watchedSpans WRITE setWatchedSpans NOTIFY watchedSpansChanged)
    // In degrees: the last one from the log or, without it, the entered one.
    Q_PROPERTY(double currentFovDeg READ currentFovDeg NOTIFY cameraChanged)
    // The size that counts now.
    Q_PROPERTY(QSize usedSize READ usedSize NOTIFY cameraChanged)
    Q_PROPERTY(double requiredCmPerPixel READ requiredCmPerPixel WRITE setRequiredCmPerPixel NOTIFY
                   requiredCmPerPixelChanged)

    // Folder with .hgt files, or MapOptions::elevationSource. Without heights the ground is considered flat.
    Q_PROPERTY(QString elevationFolder READ elevationFolder WRITE setElevationFolder NOTIFY elevationFolderChanged)
    Q_PROPERTY(bool groundKnown READ isGroundKnown NOTIFY groundChanged)
    // The file that the folder should have for this flight, but has not.
    Q_PROPERTY(QString missingElevationFile READ missingElevationFile NOTIFY groundChanged)
    // The heights come from the internet, or could not be loaded.
    Q_PROPERTY(bool groundLoading READ isGroundLoading NOTIFY groundChanged)
    Q_PROPERTY(bool groundNotLoaded READ isGroundNotLoaded NOTIFY groundChanged)

    // What the log knows about the camera.
    Q_PROPERTY(bool anglesInLog READ anglesInLog NOTIFY flightChanged)
    // The recording has no heading, the direction of flight stands for it.
    Q_PROPERTY(bool headingIsCourse READ isHeadingCourse NOTIFY flightChanged)
    Q_PROPERTY(bool fovInLog READ fovInLog NOTIFY flightChanged)
    // It was zoomed and nobody knows its view angle after that.
    Q_PROPERTY(bool zoomNotReported READ isZoomNotReported NOTIFY flightChanged)
    // The choice of the user or, without one, the angles from the log.
    Q_PROPERTY(FlightNotes::CameraDirection cameraDirection READ cameraDirection NOTIFY directionChanged)

    // Reported by the autopilot.
    Q_PROPERTY(int photoCount READ photoCount NOTIFY flightChanged)
    // The choice of the user or, without one, the photos if there are any. The time with a video is
    // never chosen by itself: nobody but the user knows whether all videos were added.
    Q_PROPERTY(FlightNotes::Filming filming READ filming NOTIFY filmingChanged)

    // Other flights over the same site. All results below are for all flights together.
    Q_PROPERTY(QList<AddedFlightItem> addedFlights READ addedFlights NOTIFY addedFlightsChanged)

    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    // False until the camera direction is known: then there is only the path to show.
    Q_PROPERTY(bool available READ isAvailable NOTIFY coverageChanged)
    Q_PROPERTY(CoverageImage coverage READ coverage NOTIFY coverageChanged)
    // The area that the videos show, whatever counts as filmed.
    Q_PROPERTY(CoverageImage videoZone READ videoZone NOTIFY coverageChanged)
    Q_PROPERTY(double detailedM2 READ detailedM2 NOTIFY coverageChanged)
    Q_PROPERTY(double coarseM2 READ coarseM2 NOTIFY coverageChanged)
    Q_PROPERTY(double missedM2 READ missedM2 NOTIFY coverageChanged)
    // Only when the watched video counts: filmed, but nobody has looked at it. Also outside the site.
    Q_PROPERTY(double notWatchedM2 READ notWatchedM2 NOTIFY coverageChanged)
    Q_PROPERTY(QList<GapItem> gaps READ gaps NOTIFY coverageChanged)
    Q_PROPERTY(double withoutPositionS READ withoutPositionS NOTIFY coverageChanged)
    Q_PROPERTY(double withoutAngleS READ withoutAngleS NOTIFY coverageChanged)
    Q_PROPERTY(int photosWithoutAngle READ photosWithoutAngle NOTIFY coverageChanged)

    // Ground area inside the frame at the time cursor.
    Q_PROPERTY(QList<QGeoCoordinate> frame READ frame NOTIFY frameChanged)
    Q_PROPERTY(PlaceItem place READ place NOTIFY placeChanged)
    // Where the selected place is in the picture of the video at the time cursor, from 0 to 1.
    Q_PROPERTY(bool placeInPicture READ isPlaceInPicture NOTIFY picturePlaceChanged)
    Q_PROPERTY(QPointF picturePlace READ picturePlace NOTIFY picturePlaceChanged)

    Q_PROPERTY(QColor detailedColor READ detailedColor CONSTANT)
    Q_PROPERTY(QColor coarseColor READ coarseColor CONSTANT)
    Q_PROPERTY(QColor missedColor READ missedColor CONSTANT)

public:
    explicit CoverageCheck(QObject *parent = nullptr);

    Q_INVOKABLE void selectPlace(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void clearPlace();
    // What the video shows at this point now. Invalid for the sky and while the camera angle is unknown.
    Q_INVOKABLE QGeoCoordinate coordinateAt(const QPointF &picturePlace) const;
    // The first of them brings its site, if the open flight has none.
    Q_INVOKABLE void addFlights(const QList<QUrl> &files);
    Q_INVOKABLE void removeFlight(int index);
    // Writes the dates again in the current language.
    Q_INVOKABLE void retranslate() { showAdded(); }

    FlightNotes *notes() const { return m_notes; }
    void setNotes(FlightNotes *notes);

    double horizontalFovDeg() const { return m_camera.horizontalFovDeg; }
    void setHorizontalFovDeg(double fovDeg);
    bool fovFromLog() const { return m_camera.fovFromLog; }
    void setFovFromLog(bool fromLog);
    int imageWidthPx() const { return m_camera.imageWidthPx; }
    void setImageWidthPx(int widthPx);
    int imageHeightPx() const { return m_camera.imageHeightPx; }
    void setImageHeightPx(int heightPx);
    QSize videoSize() const { return m_videoSize; }
    void setVideoSize(const QSize &size);
    QList<TimelineSpan> videoSpans() const { return m_videoSpans; }
    void setVideoSpans(const QList<TimelineSpan> &spans);
    QList<TimelineSpan> watchedSpans() const { return m_watchedSpans; }
    void setWatchedSpans(const QList<TimelineSpan> &spans);
    QSize usedSize() const;
    double requiredCmPerPixel() const { return m_requiredCmPerPixel; }
    void setRequiredCmPerPixel(double cmPerPixel);

    QString elevationFolder() const { return m_elevationFolder; }
    void setElevationFolder(const QString &folder);
    bool isGroundKnown() const { return !m_ground->isFlat(); }
    QString missingElevationFile() const { return m_missingElevationFile; }
    bool isGroundLoading() const { return m_groundLoading; }
    bool isGroundNotLoaded() const { return m_groundNotLoaded; }

    bool anglesInLog() const;
    bool isHeadingCourse() const;
    bool fovInLog() const;
    FlightNotes::CameraDirection cameraDirection() const;
    int photoCount() const;
    FlightNotes::Filming filming() const;
    double currentFovDeg() const;

    QList<AddedFlightItem> addedFlights() const { return m_addedItems; }

    bool isBusy() const
    {
        return m_updatePending || m_groundPending || m_added.isReading() || (m_running && !m_growing);
    }
    bool isAvailable() const { return !m_grid.cmPerPixel.empty(); }
    CoverageImage coverage() const { return m_coverage; }
    CoverageImage videoZone() const { return m_videoZone; }
    double detailedM2() const { return m_summary.detailedM2; }
    double coarseM2() const { return m_summary.coarseM2; }
    double missedM2() const { return m_summary.missedM2; }
    double notWatchedM2() const { return m_notWatchedM2; }
    QList<GapItem> gaps() const { return m_gaps; }
    // Films only what is missing, beginning with the gap closest to the takeoff point. Nothing if it
    // would take too many strips.
    std::optional<QList<QGeoCoordinate>> routeOverGaps(double stripM, std::size_t maxStrips) const;
    double withoutPositionS() const;
    double withoutAngleS() const;
    int photosWithoutAngle() const;
    // Camera settings and the added flights in several sentences, for the report.
    QString cameraText() const;
    bool isZoomNotReported() const;

    // Where the pictures of the video were taken. The site counts only when it is wanted and there is one.
    std::vector<groundseen::PicturePose> picturePoses(const groundseen::TimeRange &range, double stepM,
                                                      bool onlySite) const;
    std::optional<groundseen::PicturePose> picturePoseAt(std::int64_t timestampUs) const;
    std::optional<double> usualPictureStepM(const groundseen::TimeRange &range) const;

    // What the video shows at any moment, for those who find something in it. The metres are counted
    // in the frame of the open flight, which has to have a vehicle.
    std::optional<groundseen::CameraView> videoViewAt(std::int64_t timestampUs) const;
    groundseen::LocalFrame flightFrame() const { return groundseen::frameOf(*vehicle()); }
    const groundseen::Ground &ground() const { return *m_ground; }

    QList<QGeoCoordinate> frame() const { return m_frame; }
    PlaceItem place() const { return m_place; }
    bool isPlaceInPicture() const { return m_picturePlace.has_value(); }
    QPointF picturePlace() const { return m_picturePlace.value_or(QPointF()); }

    static QColor detailedColor() { return CoverageColors::detailed; }
    static QColor coarseColor() { return CoverageColors::coarse; }
    static QColor missedColor() { return CoverageColors::missed; }

signals:
    void notesChanged();
    void flightChanged();
    void cameraChanged();
    void requiredCmPerPixelChanged();
    void elevationFolderChanged();
    void groundChanged();
    void directionChanged();
    void filmingChanged();
    void videoSpansChanged();
    void watchedSpansChanged();
    void addedFlightsChanged();
    void busyChanged();
    void coverageChanged();
    void frameChanged();
    void placeChanged();
    void picturePlaceChanged();

private:
    // A flight that is counted.
    struct Counted {
        QString name; // empty for the open one
        std::int64_t startUs = 0;
    };

    // What a live flight may tell late.
    struct Known {
        bool anglesInLog = false;
        bool headingIsCourse = false;
        bool fovInLog = false;
        bool zoomNotReported = false;
        int photoCount = 0;
        double fovDeg = 0;
        FlightNotes::CameraDirection direction = FlightNotes::NotConfirmed;
        FlightNotes::Filming filming = FlightNotes::NotChosen;

        bool operator==(const Known &) const = default;
    };

    const groundseen::VehicleData *vehicle() const;
    // Metres of all flights are counted from the beginning of the open one.
    const groundseen::LocalFrame &localFrame() const { return m_tracks->front().frame; }
    void followAdded();
    void showAdded();
    void addTracks(std::vector<groundseen::CameraTrack> &tracks);
    void followFlight();
    Known known() const;
    void followData();
    void grow();
    void resetGround();
    void giveGroundToFlight();
    void requestGround();
    void takeGround(const GroundResult &result);
    void requestUpdate();
    void update();
    void startWorker();
    void showGrid();
    CoverageImage placed(const groundseen::CoverageGrid &grid, const QImage &image) const;
    // The settings that count now.
    groundseen::CameraSettings camera() const;
    groundseen::CameraSettings videoCamera() const;
    std::vector<groundseen::TimeRange> rangesOf(const QList<TimelineSpan> &spans) const;
    void addVideoMoments(QList<MomentItem> &moments) const;
    std::optional<groundseen::CameraView> videoView() const;
    void updateFrame();
    void updatePicturePlace();
    void updatePlace();

    QPointer<FlightNotes> m_notes;
    groundseen::CameraSettings m_camera; // as entered
    QSize m_videoSize;
    QList<TimelineSpan> m_videoSpans;
    QList<TimelineSpan> m_watchedSpans;
    double m_requiredCmPerPixel = 5;

    // Shared with the worker thread, so it is replaced and never changed.
    // The open flight comes first, also when it has no views.
    std::shared_ptr<const std::vector<groundseen::CameraTrack>> m_tracks;
    std::vector<Counted> m_counted; // describes the tracks
    // Only the time with a video. One track, or none without videos.
    std::shared_ptr<const std::vector<groundseen::CameraTrack>> m_videoTracks;
    groundseen::CoverageGrid m_grid;
    groundseen::CoverageSummary m_summary;
    CoverageImage m_coverage;
    CoverageImage m_videoZone;
    double m_notWatchedM2 = 0;
    QList<GapItem> m_gaps;
    QList<QGeoCoordinate> m_frame;
    PlaceItem m_place;
    std::optional<QPointF> m_picturePlace;

    AddedFlights m_added;
    QList<AddedFlightItem> m_addedItems;
    bool m_siteWanted = false; // the user has just added a flight

    QString m_elevationFolder;
    GroundReader m_groundReader;
    std::shared_ptr<const groundseen::Ground> m_ground; // shared with the worker thread too
    QString m_missingElevationFile;
    bool m_groundLoading = false;
    bool m_groundNotLoaded = false;
    // The last position when the ground around the track was read.
    std::optional<QGeoCoordinate> m_groundReadAt;
    bool m_groundPending = false; // the result would be wrong without it

    bool m_updatePending = false; // waits for the event loop, so that several changes count as one
    bool m_running = false;
    bool m_outdated = false; // something changed while the worker was running
    bool m_growing = false; // the worker only adds new data of a live flight
    bool m_grown = false; // there is more to add when the worker is ready
    QTimer m_growTimer;
    std::optional<Known> m_known;
    QElapsedTimer m_sinceStart;
    QElapsedTimer m_sinceFinish;
    qint64 m_lastDurationMs = 0;
};
