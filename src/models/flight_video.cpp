// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_video.h"

#include "core/flight_summary.h"
#include "models/video_telemetry.h"

#include <QFileInfo>
#include <QPromise>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

using namespace groundseen;

bool FlightVideo::Entry::covers(double timeS) const
{
    // The table of a growing file is a little behind the camera.
    const double toleranceS = growing ? 2 : 1e-6;
    return isReady() && timeS >= startS - 1e-6 && timeS <= endS + toleranceS;
}

FlightVideo::FlightVideo(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcherBase::finished, this, &FlightVideo::finishReading);
    connect(&m_watcher, &QFutureWatcherBase::progressValueChanged, this, &FlightVideo::progressChanged);
}

FlightVideo::~FlightVideo()
{
    m_watcher.cancel();
}

void FlightVideo::setNotes(FlightNotes *notes)
{
    if (m_notes == notes)
        return;
    if (m_notes) {
        m_notes->disconnect(this);
        if (flight())
            flight()->disconnect(this);
    }
    m_notes = notes;
    if (m_notes) {
        // Together with another flight and when the user changes something.
        connect(m_notes, &FlightNotes::videosChanged, this, &FlightVideo::follow);
        const auto followFlight = [this] {
            if (!flight())
                return;
            connect(flight(), &FlightReplay::positionChanged, this, &FlightVideo::followCursor, Qt::UniqueConnection);
            connect(flight(), &FlightReplay::followingChanged, this, &FlightVideo::movePlayer, Qt::UniqueConnection);
            connect(flight(), &FlightReplay::flightChanged, this, &FlightVideo::followLiveFlight, Qt::UniqueConnection);
        };
        connect(m_notes, &FlightNotes::flightChanged, this, followFlight);
        followFlight();
    }
    emit notesChanged();
    follow();
}

void FlightVideo::setPlayer(VideoPlayer *player)
{
    if (m_player == player)
        return;
    if (m_player)
        m_player->disconnect(this);
    m_player = player;
    if (m_player) {
        connect(m_player, &VideoPlayer::stateChanged, this, [this] {
            emit videoChanged();
            movePlayer();
        });
    }
    emit playerChanged();
    showCurrent();
}

void FlightVideo::setCamera(LiveVideo *camera)
{
    if (m_camera == camera)
        return;
    if (m_camera)
        m_camera->disconnect(this);
    m_camera = camera;
    if (m_camera) {
        connect(m_camera, &LiveVideo::recordingChanged, this, &FlightVideo::takeRecording);
        connect(m_camera, &LiveVideo::pictureReceived, this, &FlightVideo::showLive);
        connect(m_camera, &LiveVideo::stateChanged, this, &FlightVideo::movePlayer);
        connect(m_camera, &LiveVideo::frozenChanged, this, &FlightVideo::videoChanged);
    }
    emit cameraChanged();
    movePlayer();
}

void FlightVideo::takeRecording(const LiveVideo::Recording &recording)
{
    if (!m_notes || !flight())
        return;
    // The last word about a file of a flight that is not open any more, or that the user removed.
    if (std::ranges::find(m_videos, recording.path, &Entry::path) == m_videos.end()
        && (recording.finished || !flight()->isLive()))
        return;
    flight()->addLiveVideo({recording.startUs, recording.startUs + recording.index->durationUs});
    const auto known = std::ranges::find(m_videos, recording.path, &Entry::path);
    if (known == m_videos.end()) {
        m_videos.append({.path = recording.path, .index = recording.index, .recordedUs = recording.startUs, .growing = true});
        QList<FlightNotes::Video> videos = m_notes->videos();
        videos.append({.path = recording.path, .recordedUs = recording.startUs});
        m_notes->setVideos(videos);
        if (flight()->isFollowing()) {
            m_current = int(m_videos.size()) - 1;
            emit currentChanged();
            showCurrent();
        }
        return;
    }
    known->index = recording.index;
    known->recordedUs = recording.startUs;
    known->growing = !recording.finished;
    align(*known);
    if (recording.finished) {
        saveSpans();
        // The same id as after opening the file, so what was found is there again.
        if (flight()->isOnlyVideo() && flight()->flightId().isEmpty())
            flight()->setLiveId(flightIdOf(LoadedVideo{.path = recording.path, .index = recording.index}));
    }
    if (m_player && recording.path == current().path)
        m_player->setIndex(recording.index);
    emit videoChanged();
}

void FlightVideo::showLive(const QVideoFrame &picture, double timeS)
{
    if (const auto video = std::ranges::find(m_videos, true, &Entry::growing); video != m_videos.end() && flight())
        flight()->addLiveVideo({video->recordedUs, video->recordedUs + std::llround(timeS * 1e6)});
    if (!m_live || !m_player)
        return;
    m_player->show(picture, timeS);
    emit livePicture(picture, timeS);
}

void FlightVideo::open(const QUrl &file)
{
    const QString path = file.toLocalFile();
    if (path.isEmpty() || !flight() || !flight()->isLoaded())
        return;
    if (std::ranges::find(m_videos, path, &Entry::path) == m_videos.end()) {
        QList<FlightNotes::Video> videos = m_notes->videos();
        videos.append({.path = path});
        m_notes->setVideos(videos);
    }
    const auto added = std::ranges::find(m_videos, path, &Entry::path);
    m_current = int(added - m_videos.begin());
    emit currentChanged();
    showCurrent();
}

void FlightVideo::close()
{
    if (!m_notes)
        return;
    QList<FlightNotes::Video> videos = m_notes->videos();
    videos.removeIf([path = current().path](const FlightNotes::Video &video) { return video.path == path; });
    m_notes->setVideos(videos);
}

void FlightVideo::alignAgain()
{
    change(current().path, std::numeric_limits<double>::quiet_NaN());
}

void FlightVideo::setStartS(double startS)
{
    if (std::isfinite(startS))
        change(current().path, startS);
}

void FlightVideo::change(const QString &path, double byHandS)
{
    if (!m_notes || path.isEmpty())
        return;
    QList<FlightNotes::Video> videos = m_notes->videos();
    const auto video = std::ranges::find(videos, path, &FlightNotes::Video::path);
    // The own video of the flight gets there only when it is moved.
    if (video == videos.end())
        videos.append({.path = path, .byHandS = byHandS});
    else
        video->byHandS = byHandS;
    m_notes->setVideos(videos);
}

QStringList FlightVideo::names() const
{
    QStringList names;
    for (const Entry &video : m_videos)
        names.append(QFileInfo(video.path).fileName());
    return names;
}

void FlightVideo::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_videos.size() || m_current == index)
        return;
    m_current = index;
    emit currentChanged();
    showCurrent();
    const double beginS = std::max(startS(), 0.0);
    if (current().covers(beginS) && beginS < flight()->durationS() && !current().covers(flight()->positionS()))
        flight()->seek(beginS);
}

QList<FlightVideo::Ready> FlightVideo::readyVideos() const
{
    QList<Ready> ready;
    for (const Entry &video : m_videos) {
        if (video.isReady())
            ready.append({.path = video.path, .index = video.index, .startS = video.startS, .growing = video.growing,
                          .fromArrival = video.alignment == FromArrival});
    }
    return ready;
}

QList<TimelineSpan> FlightVideo::spans() const
{
    QList<TimelineSpan> spans;
    if (!flight())
        return spans;
    for (const Entry &video : m_videos) {
        const double startS = std::max(video.startS, 0.0);
        const double lastS = std::min(video.endS, flight()->durationS());
        if (startS < lastS)
            spans.append({.name = QFileInfo(video.path).fileName(), .startS = startS, .endS = lastS,
                          .growing = video.growing && flight()->isLive() && m_camera && !m_camera->isFrozen()});
    }
    return spans;
}

QList<TrackPieceItem> FlightVideo::tracks() const
{
    constexpr double minStepM = 1; // the same as for the whole track
    QList<TrackPieceItem> tracks;
    if (!flight() || !flight()->vehicle())
        return tracks;
    const std::vector<PositionSample> &positions = flight()->vehicle()->positions.samples();
    for (const TimelineSpan &span : spans()) {
        const auto from = std::ranges::lower_bound(positions, flight()->timestampAt(span.startS), {},
                                                   &PositionSample::timestampUs);
        const auto to = std::ranges::upper_bound(from, positions.end(), flight()->timestampAt(span.endS), {},
                                                 &PositionSample::timestampUs);
        TrackPieceItem track;
        for (const PositionSample &position : simplifiedTrack({from, to}, minStepM))
            track.path.append(QGeoCoordinate(position.latitudeDeg, position.longitudeDeg));
        if (track.path.size() > 1)
            tracks.append(track);
    }
    return tracks;
}

QSize FlightVideo::pictureSize() const
{
    const auto ready = std::ranges::find_if(m_videos, [](const Entry &video) { return video.isReady(); });
    return ready == m_videos.end() ? QSize() : ready->index->pictureSize;
}

double FlightVideo::progress() const
{
    return isReading() && m_readingPath == current().path ? m_watcher.progressValue() / 100.0 : 0;
}

QString FlightVideo::errorText() const
{
    if (current().index && !current().isReady())
        return current().index->errorText;
    return m_player ? m_player->errorText() : QString();
}

const FlightVideo::Entry &FlightVideo::current() const
{
    static const Entry none;
    return m_current < 0 ? none : m_videos[m_current];
}

// The camera may be there before the drone. Now its video gets a place in the flight.
void FlightVideo::followLiveFlight()
{
    if (flight()->isLive() && flight()->isLoaded())
        follow();
}

void FlightVideo::follow()
{
    if (!flight())
        return;
    const QString currentPath = current().path;
    const QList<Entry> before = std::exchange(m_videos, {});
    const auto add = [&](Entry video) {
        const auto old = std::ranges::find(before, video.path, &Entry::path);
        if (!video.index && old != before.end()) {
            video.index = old->index;
            video.growing = old->growing;
            if (old->recordedUs != 0)
                video.recordedUs = old->recordedUs;
        }
        align(video);
        m_videos.append(video);
    };

    const LoadedVideo own = flight()->ownVideo();
    const QList<FlightNotes::Video> added = m_notes->videos();
    if (!own.path.isEmpty())
        add({.path = own.path, .own = true, .index = own.index});
    for (const FlightNotes::Video &video : added) {
        if (video.path != own.path) {
            add({.path = video.path, .byHandS = video.byHandS, .startS = video.startS, .endS = video.endS,
                 .recordedUs = video.recordedUs});
        } else {
            m_videos.first().byHandS = video.byHandS;
            align(m_videos.first());
        }
    }

    const auto same = std::ranges::find(m_videos, currentPath, &Entry::path);
    m_current = same != m_videos.end() ? int(same - m_videos.begin()) : m_videos.isEmpty() ? -1 : 0;
    emit currentChanged();
    showCurrent();
    readNext();
    saveSpans();
}

void FlightVideo::readNext()
{
    const auto isWanted = [](const Entry &video) { return !video.index; };
    if (!m_readingPath.isEmpty()) {
        const auto read = std::ranges::find(m_videos, m_readingPath, &Entry::path);
        if (read != m_videos.end() && isWanted(*read))
            return;
        m_watcher.cancel(); // nobody needs it any more
    }
    const auto next = std::ranges::find_if(m_videos, isWanted);
    m_readingPath = isReading() ? current().path : next != m_videos.end() ? next->path : QString();
    if (m_readingPath.isEmpty())
        return;

    auto promise = std::make_shared<QPromise<Index>>();
    m_watcher.setFuture(promise->future());
    QThreadPool::globalInstance()->start([promise, path = m_readingPath] {
        promise->start();
        promise->setProgressRange(0, 100);
        promise->addResult(video::readVideoIndex(path, [&promise](double part) {
            promise->setProgressValue(int(part * 100));
            return !promise->isCanceled();
        }));
        promise->finish();
    });
}

void FlightVideo::finishReading()
{
    if (m_readingPath.isEmpty() || m_watcher.isCanceled())
        return;
    const auto read = std::ranges::find(m_videos, m_readingPath, &Entry::path);
    if (read != m_videos.end()) {
        read->index = m_watcher.result();
        align(*read);
    }
    m_readingPath.clear();
    showCurrent();
    readNext();
    saveSpans();
}

void FlightVideo::align(Entry &video) const
{
    if (!video.isReady() || !flight() || !flight()->isLoaded())
        return;
    const double lengthS = double(video.index->durationUs) / 1e6;
    video.startS = 0;
    video.alignment = Unknown;
    // A time that has nothing to do with this flight comes from a clock that was not set.
    const auto fits = [&](const std::optional<std::int64_t> &timestampUs) {
        if (!timestampUs)
            return false;
        video.startS = flight()->secondsAt(*timestampUs);
        return video.startS < flight()->durationS() && video.startS + lengthS > 0;
    };
    if (std::isfinite(video.byHandS)) {
        video.startS = video.byHandS;
        video.alignment = ByHand;
    } else if (video.recordedUs != 0) {
        // The log has the time of arrival too, while the clock of the drone may be wrong.
        video.startS = flight()->secondsAt(video.recordedUs);
        video.alignment = FromArrival;
    } else if (video.own || fits(firstPictureUs(*video.index))) {
        if (video.own)
            video.startS = flight()->secondsAt(flight()->ownVideo().startUs);
        video.alignment = FromTelemetry;
    } else if (fits(video.index->createdUs)) {
        video.alignment = FromFile;
    } else {
        video.startS = 0;
    }
    video.endS = video.startS + lengthS;
}

void FlightVideo::saveSpans()
{
    QList<FlightNotes::Video> videos = m_notes->videos();
    bool changed = false;
    for (FlightNotes::Video &video : videos) {
        const auto entry = std::ranges::find(m_videos, video.path, &Entry::path);
        if (entry == m_videos.end() || !entry->isReady() || entry->growing
            || (video.startS == entry->startS && video.endS == entry->endS && video.recordedUs == entry->recordedUs))
            continue;
        video.startS = entry->startS;
        video.endS = entry->endS;
        video.recordedUs = entry->recordedUs;
        changed = true;
    }
    if (changed)
        m_notes->setVideos(videos);
}

void FlightVideo::showCurrent()
{
    if (m_player) {
        const Entry &video = current();
        const QUrl source = video.isReady() ? QUrl::fromLocalFile(video.path) : QUrl();
        if (m_player->source() != source)
            m_player->open(source, video.index);
    }
    emit progressChanged();
    emit videoChanged();
    movePlayer();
}

void FlightVideo::followCursor()
{
    const double timeS = flight()->positionS();
    if (!isReading() && !current().covers(timeS)) {
        const auto other = std::ranges::find_if(m_videos, [timeS](const Entry &video) { return video.covers(timeS); });
        if (other != m_videos.end()) {
            m_current = int(other - m_videos.begin());
            emit currentChanged();
            showCurrent();
            return;
        }
    }
    movePlayer();
}

void FlightVideo::movePlayer()
{
    // During a break of the connection the last picture stays: the file has nothing newer.
    const bool live = m_camera && m_camera->isActive() && flight() && flight()->isLive() && flight()->isFollowing()
        && (m_live || m_camera->state() == LiveVideo::Playing);
    bool atCursor = live;
    if (!live && m_player && m_player->isLoaded() && flight() && flight()->isLoaded()) {
        const double timeS = flight()->positionS();
        atCursor = current().covers(timeS);
        if (atCursor)
            m_player->setTimeS(std::max(timeS - startS(), 0.0));
    }
    if (m_atCursor == atCursor && m_live == live)
        return;
    m_atCursor = atCursor;
    m_live = live;
    emit cursorChanged();
}
