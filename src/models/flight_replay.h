// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/chart_data.h"
#include "analysis/flight_analysis.h"
#include "core/vehicle_state.h"
#include "models/flight_loader.h"
#include "models/timeline_items.h"
#include "sources/udp_link.h"

#include <QDateTime>
#include <QFutureWatcher>
#include <QGeoCoordinate>
#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <vector>

// A flight for QML: the whole flight as track and charts, and the state of the drone at the
// time cursor. It comes from a log or grows while the drone is in the air.
// Unknown numbers are NaN, an unknown count is -1.
class FlightReplay : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(double loadingPart READ loadingPart NOTIFY loadingPartChanged) // from 0 to 1, for large videos
    Q_PROPERTY(QString errorText READ errorText NOTIFY loadingChanged)

    Q_PROPERTY(bool loaded READ isLoaded NOTIFY flightChanged)
    // A video without telemetry: it can be watched and searched, but nobody knows where it was filmed.
    Q_PROPERTY(bool onlyVideo READ isOnlyVideo NOTIFY flightChanged)
    Q_PROPERTY(QString title READ title NOTIFY textsChanged)
    Q_PROPERTY(double durationS READ durationS NOTIFY positionChanged)
    // How much time the time line shows. A flight that has just begun does not fill it, or everything on it
    // would jump with every second.
    Q_PROPERTY(double timeScaleS READ timeScaleS NOTIFY timeScaleChanged)
    Q_PROPERTY(double skippedBytes READ skippedBytes NOTIFY dataChanged)
    Q_PROPERTY(QList<QGeoCoordinate> track READ track NOTIFY dataChanged)
    // Invalid when the recording begins in the air.
    Q_PROPERTY(QGeoCoordinate takeoffCoordinate READ takeoffCoordinate NOTIFY dataChanged)
    // Where the drone was seen last, wherever the time cursor is.
    Q_PROPERTY(QGeoCoordinate latestCoordinate READ latestCoordinate NOTIFY positionChanged)
    // Where the next route would begin: the takeoff place, or the drone that is in the air now.
    Q_PROPERTY(QGeoCoordinate routeStart READ routeStart NOTIFY dataChanged)
    Q_PROPERTY(QList<TimelineSpan> phases READ phases NOTIFY textsChanged)
    Q_PROPERTY(QList<MessageItem> messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QList<TimelineSpan> modes READ modes NOTIFY dataChanged)
    Q_PROPERTY(double timeMarkStepS READ timeMarkStepS NOTIFY timeScaleChanged)
    Q_PROPERTY(ChartData altitudeChart READ altitudeChart NOTIFY dataChanged)
    Q_PROPERTY(ChartData speedChart READ speedChart NOTIFY dataChanged)
    Q_PROPERTY(ChartData batteryChart READ batteryChart NOTIFY dataChanged)
    Q_PROPERTY(ChartData linkChart READ linkChart NOTIFY dataChanged)

    Q_PROPERTY(QList<EventItem> events READ events NOTIFY eventsChanged)
    Q_PROPERTY(int warningCount READ warningCount NOTIFY eventsChanged)
    // Changing a limit searches the flight again.
    Q_PROPERTY(int batteryLimitPercent READ batteryLimitPercent WRITE setBatteryLimitPercent NOTIFY limitsChanged)
    Q_PROPERTY(int altitudeLimitM READ altitudeLimitM WRITE setAltitudeLimitM NOTIFY limitsChanged)

    // New data keeps arriving.
    Q_PROPERTY(bool live READ isLive NOTIFY liveChanged)
    // The time cursor moves together with the live data.
    Q_PROPERTY(bool following READ isFollowing NOTIFY followingChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(double playbackSpeed READ playbackSpeed WRITE setPlaybackSpeed NOTIFY playbackSpeedChanged)

    Q_PROPERTY(double positionS READ positionS NOTIFY positionChanged)
    Q_PROPERTY(QGeoCoordinate coordinate READ coordinate NOTIFY positionChanged)
    Q_PROPERTY(double headingDeg READ headingDeg NOTIFY positionChanged)
    Q_PROPERTY(double altitudeM READ altitudeM NOTIFY positionChanged)
    // Above the ground below. NaN when its height is not known.
    Q_PROPERTY(double heightAboveGroundM READ heightAboveGroundM NOTIFY positionChanged)
    Q_PROPERTY(double speedMps READ speedMps NOTIFY positionChanged)
    Q_PROPERTY(double batteryPercent READ batteryPercent NOTIFY positionChanged)
    Q_PROPERTY(double batteryVoltageV READ batteryVoltageV NOTIFY positionChanged)
    Q_PROPERTY(bool gpsLost READ isGpsLost NOTIFY positionChanged)
    Q_PROPERTY(int satellites READ satellites NOTIFY positionChanged)
    Q_PROPERTY(double linkPercent READ linkPercent NOTIFY positionChanged)
    Q_PROPERTY(bool linkLost READ isLinkLost NOTIFY positionChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY positionChanged)
    // Index of the last message sent before the time cursor, or -1.
    Q_PROPERTY(int currentMessage READ currentMessage NOTIFY positionChanged)

public:
    explicit FlightReplay(QObject *parent = nullptr);
    ~FlightReplay() override;

    // Reads the file in the background. A flight that is already open stays until
    // the new one has been read successfully. Does nothing during a live flight.
    Q_INVOKABLE void open(const QUrl &file);
    Q_INVOKABLE void clearError();
    // Shows a problem that has nothing to do with reading the file.
    Q_INVOKABLE void showError(const QString &text);
    // Makes the texts of the flight again in the current language.
    Q_INVOKABLE void retranslate();
    // Stops following a live flight, except for a jump to its end.
    Q_INVOKABLE void seek(double timeS);
    Q_INVOKABLE void togglePlaying();
    // Moves the time cursor while playing. The screen calls it for every frame.
    Q_INVOKABLE void advance(double elapsedS);

    // Closes the open flight and shows the first drone that sends something.
    void startLive();
    // Messages in the order of arrival. The time goes on also when there are none.
    void addLive(const std::vector<groundseen::ReceivedMessage> &messages, std::int64_t nowUs);
    // A camera without a drone: the flight lasts as long as its video, until a drone sends something.
    void addLiveVideo(const groundseen::TimeRange &filmed);
    // May come after the end.
    void setLiveId(const QString &id);
    // MAVLink number of the drone, 0 before it was heard.
    std::uint8_t liveSystemId() const { return m_liveSystemId; }
    // The flight stays open for review.
    Q_INVOKABLE void finishLive();

    // Values at any moment, for reading a chart. NaN while the link is lost
    // and when the moment itself is NaN.
    Q_INVOKABLE double altitudeAt(double timeS) const;
    Q_INVOKABLE double speedAt(double timeS) const;
    Q_INVOKABLE double batteryAt(double timeS) const;
    Q_INVOKABLE double linkAt(double timeS) const;
    QGeoCoordinate latestCoordinate() const;

    // For other models. Nullptr when no flight is open; changes with flightChanged.
    const groundseen::VehicleData *vehicle() const { return m_vehicle; }
    // The route that a station sent to the drone or read from it, if the recording has one.
    const std::optional<groundseen::ReadRoute> &recordedRoute() const { return m_flight.route; }
    // The video that the flight was read from, if it was one.
    const LoadedVideo &ownVideo() const { return m_flight.video; }
    // Tells one recording from another.
    QString flightId() const { return m_vehicle ? m_flight.id : QString(); }
    bool isLive() const { return m_live; }
    // Received by this program, now or before, and not read from a file.
    bool isReceived() const { return m_received; }
    bool isFollowing() const { return m_following; }
    // Conversion between seconds of the flight and time of the samples.
    std::int64_t timestampAt(double timeS) const;
    double secondsAt(std::int64_t timestampUs) const;
    // Empty when nobody knows when a video was made.
    Q_INVOKABLE QString dayTimeAt(double timeS) const;

    bool isLoading() const { return m_loading; }
    double loadingPart() const { return m_watcher.progressValue() / 100.0; }
    QString errorText() const { return m_errorText; }

    bool isLoaded() const { return m_vehicle != nullptr; }
    bool isOnlyVideo() const { return m_vehicle && !m_vehicle->timeRange(); }
    QString title() const { return m_title; }
    QString logName() const { return m_logName; }
    QDateTime startTime() const;
    double durationS() const;
    double skippedBytes() const { return double(m_flight.stats.skippedByteCount); }
    QList<QGeoCoordinate> track() const;
    QGeoCoordinate takeoffCoordinate() const;
    QGeoCoordinate routeStart() const;
    QList<TimelineSpan> phases() const { return m_phases; }
    QList<MessageItem> messages() const { return m_messages; }
    QList<TimelineSpan> modes() const { return m_modes; }
    double timeScaleS() const { return m_timeScaleS; }
    double timeMarkStepS() const;
    ChartData altitudeChart() const { return m_altitudeChart; }
    ChartData speedChart() const { return m_speedChart; }
    ChartData batteryChart() const { return m_batteryChart; }
    ChartData linkChart() const { return m_linkChart; }

    QList<EventItem> events() const { return m_events; }
    int warningCount() const;
    int batteryLimitPercent() const { return m_settings.batteryLimitPercent; }
    void setBatteryLimitPercent(int percent);
    int altitudeLimitM() const { return int(m_settings.altitudeLimitM); }
    void setAltitudeLimitM(int altitudeM);

    // The heights belong to the shown flight only.
    void setGround(const groundseen::GroundMap &ground);

    bool isPlaying() const { return m_playing; }
    double playbackSpeed() const { return m_playbackSpeed; }
    void setPlaybackSpeed(double speed);

    double positionS() const;
    QGeoCoordinate coordinate() const;
    double headingDeg() const;
    double altitudeM() const;
    double heightAboveGroundM() const;
    double speedMps() const;
    double batteryPercent() const;
    double batteryVoltageV() const;
    bool isGpsLost() const;
    int satellites() const;
    double linkPercent() const;
    bool isLinkLost() const { return m_state.linkLost; }
    QString mode() const;
    int currentMessage() const;

signals:
    void loadingChanged();
    void loadingPartChanged();
    void flightChanged(); // another flight, or none
    void flightIdChanged(); // a new recording gets its id a little later
    void dataChanged(); // together with flightChanged and about once a second while live
    void messagesChanged();
    void liveChanged();
    void followingChanged();
    void textsChanged(); // together with dataChanged and after a change of the language
    void eventsChanged();
    void limitsChanged();
    void playingChanged();
    void playbackSpeedChanged();
    void positionChanged();
    void timeScaleChanged();

private:
    bool isDateKnown() const;
    void finishLoading();
    void stopLoading();
    void showFlight();
    void showData();
    void makeTexts();
    void findEvents();
    void setPlaying(bool playing);
    void setFollowing(bool following);
    groundseen::VehicleState receivedStateAt(double timeS) const;
    void moveTo(std::int64_t timestampUs);
    void updateTimeScale();

    LoadedFlight m_flight;
    QString m_logName;
    const groundseen::VehicleData *m_vehicle = nullptr; // points into m_flight
    groundseen::TimeRange m_range;
    QString m_title;
    ChartData m_altitudeChart;
    ChartData m_speedChart;
    ChartData m_batteryChart;
    ChartData m_linkChart;
    QList<TimelineSpan> m_modes;
    QList<TimelineSpan> m_phases;
    QList<MessageItem> m_messages;
    QList<EventItem> m_events;
    groundseen::AnalysisSettings m_settings;
    groundseen::GroundMap m_ground;

    bool m_live = false;
    bool m_received = false;
    bool m_following = false;
    groundseen::VehicleData *m_liveVehicle = nullptr; // the same as m_vehicle
    std::uint8_t m_liveSystemId = 0;
    std::int64_t m_nextRefreshUs = 0;

    double m_timeScaleS = 0;
    std::int64_t m_positionUs = 0;
    groundseen::VehicleState m_state;
    bool m_playing = false;
    double m_playbackSpeed = 1;

    bool m_loading = false;
    QString m_errorText;
    QString m_loadingName;
    QFutureWatcher<LoadedFlight> m_watcher;
};
