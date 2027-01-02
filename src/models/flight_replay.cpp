// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_replay.h"

#include "core/chart_series.h"
#include "core/flight_summary.h"
#include "core/link_quality.h"
#include "core/mode_spans.h"
#include "mavlink/message_decoder.h"
#include "models/event_text.h"

#include <QDateTime>
#include <QFuture>
#include <QLocale>
#include <QPromise>
#include <QThreadPool>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

using namespace groundseen;

namespace {

constexpr double kUsPerSecond = 1e6;
constexpr double kUnknown = std::numeric_limits<double>::quiet_NaN();
// Enough for a chart as wide as the screen.
constexpr std::size_t kChartIntervals = 600;
constexpr double kMinTrackStepM = 1;
constexpr int kMaxTimeMarks = 10;
constexpr std::int64_t kRefreshIntervalUs = 1'000'000;

double secondsBetween(std::int64_t startUs, std::int64_t endUs)
{
    return double(endUs - startUs) / kUsPerSecond;
}

QGeoCoordinate coordinateOf(const PositionSample &sample)
{
    return QGeoCoordinate(sample.latitudeDeg, sample.longitudeDeg);
}

// valueOf returns NaN for samples that should not be drawn. Gaps are sorted by time.
template <typename Sample, typename ValueOf>
ChartData chartOf(const std::vector<Sample> &samples, const TimeRange &range,
                  const std::vector<TimeRange> &gaps, ValueOf valueOf)
{
    ChartData chart;
    double highest = 0;
    std::vector<ChartPoint> segment;

    const auto finishSegment = [&] {
        if (segment.empty())
            return;
        // Each segment gets a share of points that matches its length.
        const double share = (segment.back().timeS - segment.front().timeS)
            / std::max(secondsBetween(range.startUs, range.endUs), 1.0);
        QList<QPointF> points;
        for (const ChartPoint &point :
             thinnedOut(segment, std::size_t(std::ceil(share * kChartIntervals)))) {
            points.append(QPointF(point.timeS, point.value));
            chart.minimum = std::min(chart.minimum, point.value);
            highest = std::max(highest, point.value);
        }
        chart.segments.append(points);
        segment.clear();
    };

    auto gap = gaps.begin();
    for (const Sample &sample : samples) {
        const double value = valueOf(sample);
        if (std::isnan(value))
            continue;
        if (gap != gaps.end() && sample.timestampUs >= gap->endUs) {
            finishSegment();
            while (gap != gaps.end() && sample.timestampUs >= gap->endUs)
                ++gap;
        }
        segment.push_back({secondsBetween(range.startUs, sample.timestampUs), value});
    }
    finishSegment();
    chart.maximum = roundAxisMaximum(highest);
    return chart;
}

struct LinkSample {
    std::int64_t timestampUs = 0;
    double percent = kUnknown;
};

std::vector<LinkSample> linkSamplesOf(const VehicleData &vehicle, const TimeRange &range)
{
    constexpr std::int64_t stepUs = 1'000'000;
    std::vector<LinkSample> samples;
    for (std::int64_t timestampUs = range.startUs; timestampUs <= range.endUs; timestampUs += stepUs) {
        const VehicleState state = stateAt(vehicle, timestampUs);
        if (!state.linkLost)
            samples.push_back({timestampUs, state.linkQualityPercent.value_or(kUnknown)});
    }
    return samples;
}

QList<TimelineSpan> modesOf(const VehicleData &vehicle, std::int64_t startUs)
{
    QList<TimelineSpan> modes;
    for (const ModeSpan &span : modeSpans(vehicle)) {
        modes.append({.name = QString::fromStdString(span.modeName),
                      .startS = secondsBetween(startUs, span.range.startUs),
                      .endS = secondsBetween(startUs, span.range.endUs)});
    }
    return modes;
}

QString phaseName(FlightPhase phase)
{
    switch (phase) {
    case FlightPhase::Takeoff:
        return FlightReplay::tr("Takeoff");
    case FlightPhase::Flight:
        return FlightReplay::tr("Flight");
    case FlightPhase::Return:
        return FlightReplay::tr("Return");
    }
    return {};
}

QList<TimelineSpan> phaseSpansOf(const VehicleData &vehicle, std::int64_t startUs)
{
    QList<TimelineSpan> phases;
    for (const PhaseSpan &span : phasesOf(vehicle)) {
        phases.append({.name = phaseName(span.phase),
                       .startS = secondsBetween(startUs, span.range.startUs),
                       .endS = secondsBetween(startUs, span.range.endUs)});
    }
    return phases;
}

QList<MessageItem> messagesOf(const VehicleData &vehicle, std::int64_t startUs)
{
    QList<MessageItem> messages;
    for (const MessageSample &sample : vehicle.messages.samples()) {
        messages.append({.timeS = secondsBetween(startUs, sample.timestampUs),
                         .warning = sample.level != MessageLevel::Info,
                         .text = QString::fromStdString(sample.text).simplified()});
    }
    return messages;
}

double percentOf(const BatterySample &sample)
{
    return sample.remainingPercent ? *sample.remainingPercent : kUnknown;
}

} // namespace

FlightReplay::FlightReplay(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcherBase::finished, this, &FlightReplay::finishLoading);
    connect(&m_watcher, &QFutureWatcherBase::progressValueChanged, this, &FlightReplay::loadingPartChanged);
}

FlightReplay::~FlightReplay()
{
    stopLoading();
}

void FlightReplay::open(const QUrl &file)
{
    if (m_live)
        return;
    stopLoading();
    m_loading = true;
    m_loadingName = file.fileName();
    m_errorText.clear();
    emit loadingChanged();

    auto promise = std::make_shared<QPromise<LoadedFlight>>();
    m_watcher.setFuture(promise->future());
    QThreadPool::globalInstance()->start([promise, path = file.toLocalFile()] {
        promise->start();
        promise->setProgressRange(0, 100);
        promise->addResult(loadFlight(path, [&promise](double part) {
            promise->setProgressValue(int(part * 100));
            return !promise->isCanceled();
        }));
        promise->finish();
    });
}

// The user has opened something else, or closes the program.
void FlightReplay::stopLoading()
{
    m_loading = false;
    m_watcher.cancel();
}

void FlightReplay::clearError()
{
    showError({});
}

void FlightReplay::showError(const QString &text)
{
    m_errorText = text;
    emit loadingChanged();
}

void FlightReplay::finishLoading()
{
    if (!m_loading || m_watcher.isCanceled())
        return;
    LoadedFlight flight = m_watcher.future().takeResult();
    m_loading = false;
    m_errorText = flight.error;
    if (flight.error.isEmpty()) {
        setPlaying(false);
        m_received = false;
        m_flight = std::move(flight);
        m_logName = m_loadingName;
        m_vehicle = m_flight.store.mainVehicle();
        showFlight();
    }
    emit loadingChanged();
}

// Shows another flight from its beginning, or an empty screen.
void FlightReplay::showFlight()
{
    m_range = m_vehicle ? m_vehicle->timeRange().value_or(TimeRange{}) : TimeRange{};
    if (isOnlyVideo()) {
        const LoadedVideo &video = m_flight.video;
        m_range = {video.startUs, video.startUs + (video.index ? video.index->durationUs : 0)};
    }
    m_ground = {};
    m_positionUs = m_range.startUs;
    m_state = m_vehicle ? stateAt(*m_vehicle, m_positionUs) : VehicleState{};
    updateTimeScale();
    showData();
    emit flightChanged();
    emit flightIdChanged();
    emit positionChanged();
}

void FlightReplay::showData()
{
    if (m_vehicle) {
        const std::vector<TimeRange> gaps = linkGaps(*m_vehicle);
        const auto &motion = m_vehicle->motion.samples();
        m_modes = modesOf(*m_vehicle, m_range.startUs);
        if (!m_modes.isEmpty())
            m_modes.last().growing = m_live;
        m_altitudeChart = chartOf(motion, m_range, gaps, [](const MotionSample &sample) {
            return sample.altitudeAboveHomeM;
        });
        m_speedChart = chartOf(motion, m_range, gaps,
                               [](const MotionSample &sample) { return sample.groundSpeedMps; });
        m_batteryChart = chartOf(m_vehicle->batteries.samples(), m_range, gaps, percentOf);
        m_linkChart = chartOf(linkSamplesOf(*m_vehicle, m_range), m_range, gaps,
                              [](const LinkSample &sample) { return sample.percent; });
    } else {
        m_modes.clear();
        m_altitudeChart = m_speedChart = m_batteryChart = m_linkChart = {};
    }
    makeTexts();
    emit dataChanged();

    // A list on the screen loses its place when it is replaced, so only real changes count.
    const QList<MessageItem> messages =
        m_vehicle ? messagesOf(*m_vehicle, m_range.startUs) : QList<MessageItem>();
    if (m_messages != messages) {
        m_messages = messages;
        emit messagesChanged();
    }
    findEvents();
}

void FlightReplay::startLive()
{
    if (m_live)
        return;
    stopLoading();
    m_errorText.clear();
    emit loadingChanged();
    setPlaying(false);
    m_live = m_received = true;
    emit liveChanged();
    m_flight = {};
    m_logName.clear();
    m_vehicle = m_liveVehicle = nullptr;
    m_liveSystemId = 0;
    showFlight();
    setFollowing(true);
}

void FlightReplay::addLive(const std::vector<ReceivedMessage> &messages, std::int64_t nowUs)
{
    if (!m_live)
        return;
    for (const ReceivedMessage &received : messages)
        decodeMessage(received.timestampUs, received.message, m_flight.store);

    const bool isFirst = !m_liveVehicle;
    if (isFirst) {
        // The first drone stays even when another one sends more.
        for (const auto &[systemId, vehicle] : m_flight.store.vehicles()) {
            if (!vehicle.heartbeats.samples().empty()) {
                m_vehicle = m_liveVehicle = &m_flight.store.vehicle(systemId);
                m_liveSystemId = std::uint8_t(systemId);
                break;
            }
        }
        if (!m_liveVehicle)
            return;
    }
    m_liveVehicle->listenedUntilUs = nowUs;
    if (isFirst) {
        showFlight();
    } else {
        m_range = m_vehicle->timeRange().value_or(TimeRange{});
    }
    // Also when the cursor stays: the state points to samples, and they have moved in memory.
    moveTo(m_following ? m_range.endUs : m_positionUs);

    if (nowUs < m_nextRefreshUs)
        return;
    if (!isFirst)
        showData();
    m_nextRefreshUs = nowUs + kRefreshIntervalUs;
}

void FlightReplay::addLiveVideo(const TimeRange &filmed)
{
    // The end of a video is known a little after the end of the flight.
    if (!m_received || (m_vehicle && !isOnlyVideo()))
        return;
    if (!m_vehicle) {
        m_vehicle = &m_flight.store.vehicle(0);
        m_flight.video.startUs = filmed.startUs;
        showFlight();
    }
    m_range.endUs = std::max(m_range.endUs, filmed.endUs);
    moveTo(m_following ? m_range.endUs : m_positionUs);
    if (!m_live || filmed.endUs >= m_nextRefreshUs) {
        emit dataChanged();
        m_nextRefreshUs = filmed.endUs + kRefreshIntervalUs;
    }
}

void FlightReplay::setLiveId(const QString &id)
{
    if (!m_received || m_flight.id == id)
        return;
    m_flight.id = id;
    emit flightIdChanged();
}

void FlightReplay::finishLive()
{
    if (!m_live)
        return;
    m_live = false;
    setFollowing(false);
    m_nextRefreshUs = 0;
    if (m_liveVehicle) {
        // From here on the flight is the same as after opening its log.
        m_liveVehicle->listenedUntilUs = silenceEndUs(*m_vehicle, m_liveVehicle->listenedUntilUs);
        m_liveVehicle = nullptr;
        m_range = m_vehicle->timeRange().value_or(TimeRange{});
        moveTo(m_positionUs);
        showData();
    }
    emit liveChanged();
}

QList<QGeoCoordinate> FlightReplay::track() const
{
    QList<QGeoCoordinate> track;
    if (m_vehicle) {
        for (const PositionSample &sample : simplifiedTrack(m_vehicle->positions.samples(), kMinTrackStepM))
            track.append(coordinateOf(sample));
    }
    return track;
}

void FlightReplay::makeTexts()
{
    if (!m_vehicle) {
        m_title.clear();
        m_phases.clear();
        emit textsChanged();
        return;
    }
    // Many files do not say when they were made.
    m_title = !isDateKnown()
        ? m_logName
        : QLocale().toString(startTime(), QStringLiteral("d MMM yyyy, HH:mm 'UTC'"));
    m_phases = phaseSpansOf(*m_vehicle, m_range.startUs);
    if (!m_phases.isEmpty())
        m_phases.last().growing = m_live;
    emit textsChanged();
}

void FlightReplay::retranslate()
{
    if (!m_vehicle)
        return;
    makeTexts();
    findEvents();
}

bool FlightReplay::isDateKnown() const
{
    return m_vehicle && (!isOnlyVideo() || m_received);
}

QString FlightReplay::dayTimeAt(double timeS) const
{
    if (!isDateKnown() || std::isnan(timeS))
        return {};
    const QDateTime moment = QDateTime::fromMSecsSinceEpoch(timestampAt(timeS) / 1000, QTimeZone::UTC);
    return QLocale().toString(moment, QStringLiteral("HH:mm:ss 'UTC'"));
}

QDateTime FlightReplay::startTime() const
{
    return QDateTime::fromMSecsSinceEpoch(m_range.startUs / 1000, QTimeZone::UTC);
}

void FlightReplay::findEvents()
{
    QList<EventItem> items;
    if (m_vehicle) {
        const std::vector<FlightEvent> events = analyseFlight(*m_vehicle, m_settings, m_ground);
        for (const FlightEvent &event : events) {
            items.append({
                .key = QStringLiteral("%1-%2").arg(int(event.type)).arg(event.range.startUs),
                .timeS = secondsBetween(m_range.startUs, event.range.startUs),
                .endS = secondsBetween(m_range.startUs, event.range.endUs),
                .warning = event.severity == Severity::Warning,
                .title = eventTitle(event),
                .detail = eventDetail(event, events),
                .coordinate = event.position ? coordinateOf(*event.position) : QGeoCoordinate(),
            });
        }
    }
    if (m_events == items)
        return;
    m_events = items;
    emit eventsChanged();
}

int FlightReplay::warningCount() const
{
    return int(std::ranges::count_if(m_events, &EventItem::warning));
}

void FlightReplay::setBatteryLimitPercent(int percent)
{
    // The value may come from a damaged settings file.
    percent = std::clamp(percent, 1, 99);
    if (m_settings.batteryLimitPercent == percent)
        return;
    m_settings.batteryLimitPercent = percent;
    emit limitsChanged();
    findEvents();
}

void FlightReplay::setAltitudeLimitM(int altitudeM)
{
    altitudeM = std::clamp(altitudeM, 1, 10'000);
    if (altitudeLimitM() == altitudeM)
        return;
    m_settings.altitudeLimitM = altitudeM;
    emit limitsChanged();
    findEvents();
}

void FlightReplay::setGround(const GroundMap &ground)
{
    if (!ground.ground && !m_ground.ground)
        return;
    m_ground = ground;
    emit positionChanged();
    findEvents();
}

void FlightReplay::moveTo(std::int64_t timestampUs)
{
    if (!m_vehicle)
        return;
    m_positionUs = clampTo(m_range, timestampUs);
    m_state = stateAt(*m_vehicle, m_positionUs);
    updateTimeScale();
    emit positionChanged();
}

void FlightReplay::updateTimeScale()
{
    constexpr double shortestLiveS = 60;
    constexpr double leastGrowth = 1.001; // less than that nobody sees, and everything is drawn anew
    const double scaleS = m_live && m_vehicle ? std::max(durationS(), shortestLiveS) : durationS();
    if (m_timeScaleS == scaleS || (m_live && scaleS > m_timeScaleS && scaleS < m_timeScaleS * leastGrowth))
        return;
    m_timeScaleS = scaleS;
    emit timeScaleChanged();
}

void FlightReplay::seek(double timeS)
{
    if (std::isnan(timeS))
        return;
    moveTo(timestampAt(timeS));
    setFollowing(m_live && m_positionUs >= m_range.endUs);
}

std::int64_t FlightReplay::timestampAt(double timeS) const
{
    // Limits the value first: a huge one does not fit into an integer.
    const double insideS = std::clamp(timeS, 0.0, durationS());
    return m_range.startUs + std::llround(insideS * kUsPerSecond);
}

double FlightReplay::secondsAt(std::int64_t timestampUs) const
{
    return secondsBetween(m_range.startUs, timestampUs);
}

QGeoCoordinate FlightReplay::latestCoordinate() const
{
    return m_vehicle && !m_vehicle->positions.samples().empty()
        ? coordinateOf(m_vehicle->positions.samples().back())
        : QGeoCoordinate();
}

QGeoCoordinate FlightReplay::takeoffCoordinate() const
{
    const std::optional<GeoPoint> place = m_vehicle ? takeoffPlace(*m_vehicle) : std::nullopt;
    return place ? QGeoCoordinate(place->latitudeDeg, place->longitudeDeg) : QGeoCoordinate();
}

QGeoCoordinate FlightReplay::routeStart() const
{
    constexpr double airborneM = 2;
    if (m_live && m_vehicle && !m_vehicle->motion.samples().empty()) {
        const HeartbeatSample *heartbeat = stateAt(*m_vehicle, m_range.endUs).heartbeat;
        // A drone that already flies the route has begun it at the takeoff place.
        const bool onRoute = heartbeat && heartbeat->modeName == "AUTO";
        if (m_vehicle->motion.samples().back().altitudeAboveHomeM > airborneM && !onRoute)
            return latestCoordinate();
    }
    return takeoffCoordinate();
}

// Unlike the readings at the time cursor, charts do not repeat old values during a gap.
VehicleState FlightReplay::receivedStateAt(double timeS) const
{
    if (!m_vehicle || std::isnan(timeS))
        return {};
    const VehicleState state = stateAt(*m_vehicle, timestampAt(timeS));
    return state.linkLost ? VehicleState{} : state;
}

double FlightReplay::altitudeAt(double timeS) const
{
    const VehicleState state = receivedStateAt(timeS);
    return state.motion ? state.motion->altitudeAboveHomeM : kUnknown;
}

double FlightReplay::speedAt(double timeS) const
{
    const VehicleState state = receivedStateAt(timeS);
    return state.motion ? state.motion->groundSpeedMps : kUnknown;
}

double FlightReplay::batteryAt(double timeS) const
{
    const VehicleState state = receivedStateAt(timeS);
    return state.battery ? percentOf(*state.battery) : kUnknown;
}

double FlightReplay::linkAt(double timeS) const
{
    return receivedStateAt(timeS).linkQualityPercent.value_or(kUnknown);
}

double FlightReplay::timeMarkStepS() const
{
    return groundseen::timeMarkStepS(m_timeScaleS, kMaxTimeMarks);
}

void FlightReplay::advance(double elapsedS)
{
    if (!m_playing)
        return;
    seek(positionS() + elapsedS * m_playbackSpeed);
    if (m_positionUs >= m_range.endUs)
        setPlaying(false); // a live flight is followed from here
}

void FlightReplay::togglePlaying()
{
    if (!m_vehicle)
        return;
    if (m_following) {
        setFollowing(false);
        return;
    }
    if (!m_playing && m_positionUs >= m_range.endUs)
        moveTo(m_range.startUs);
    setPlaying(!m_playing);
}

void FlightReplay::setFollowing(bool following)
{
    if (following)
        setPlaying(false);
    if (m_following == following)
        return;
    m_following = following;
    emit followingChanged();
}

void FlightReplay::setPlaying(bool playing)
{
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
}

void FlightReplay::setPlaybackSpeed(double speed)
{
    if (m_playbackSpeed == speed)
        return;
    m_playbackSpeed = speed;
    emit playbackSpeedChanged();
}

double FlightReplay::durationS() const
{
    return secondsBetween(m_range.startUs, m_range.endUs);
}

double FlightReplay::positionS() const
{
    return m_vehicle ? secondsBetween(m_range.startUs, m_positionUs) : 0;
}

QGeoCoordinate FlightReplay::coordinate() const
{
    return m_state.position ? coordinateOf(*m_state.position) : QGeoCoordinate();
}

double FlightReplay::headingDeg() const
{
    return m_state.attitude ? m_state.attitude->headingDeg : kUnknown;
}

double FlightReplay::altitudeM() const
{
    return m_state.motion ? m_state.motion->altitudeAboveHomeM : kUnknown;
}

double FlightReplay::heightAboveGroundM() const
{
    if (!m_state.motion || !m_state.position)
        return kUnknown;
    const GeoPoint place{m_state.position->latitudeDeg, m_state.position->longitudeDeg};
    return m_ground.heightAboveGroundM(place, m_state.motion->altitudeAboveHomeM).value_or(kUnknown);
}

double FlightReplay::speedMps() const
{
    return m_state.motion ? m_state.motion->groundSpeedMps : kUnknown;
}

double FlightReplay::batteryPercent() const
{
    return m_state.battery ? percentOf(*m_state.battery) : kUnknown;
}

double FlightReplay::batteryVoltageV() const
{
    return m_state.battery ? m_state.battery->voltageV.value_or(kUnknown) : kUnknown;
}

double FlightReplay::linkPercent() const
{
    return m_state.linkQualityPercent.value_or(kUnknown);
}

bool FlightReplay::isGpsLost() const
{
    return m_state.gps && !m_state.gps->hasFix;
}

int FlightReplay::satellites() const
{
    return m_state.gps ? m_state.gps->satelliteCount.value_or(-1) : -1;
}

QString FlightReplay::mode() const
{
    return m_state.heartbeat ? QString::fromStdString(m_state.heartbeat->modeName) : QString();
}

int FlightReplay::currentMessage() const
{
    const auto next = std::ranges::upper_bound(m_messages, positionS(), {}, &MessageItem::timeS);
    return int(next - m_messages.begin()) - 1;
}
