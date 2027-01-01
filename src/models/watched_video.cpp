// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/watched_video.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>

using namespace groundseen;

void WatchedVideo::setVideo(FlightVideo *video)
{
    if (m_video == video)
        return;
    if (m_video)
        m_video->disconnect(this);
    m_video = video;
    if (m_video) {
        connect(m_video, &FlightVideo::notesChanged, this, &WatchedVideo::follow);
        connect(m_video, &FlightVideo::currentChanged, this, &WatchedVideo::changed);
        connect(m_video, &FlightVideo::videoChanged, this, &WatchedVideo::changed);
    }
    emit videoChanged();
    follow();
}

void WatchedVideo::follow()
{
    if (!notes())
        return;
    connect(notes(), &FlightNotes::flightChanged, this, &WatchedVideo::follow, Qt::UniqueConnection);
    connect(notes(), &FlightNotes::watchedChanged, this, &WatchedVideo::changed, Qt::UniqueConnection);
    connect(notes(), &FlightNotes::reloaded, this, &WatchedVideo::forget, Qt::UniqueConnection);
    if (!flight())
        return;
    connect(flight(), &FlightReplay::positionChanged, this, &WatchedVideo::takeMoment, Qt::UniqueConnection);
    connect(flight(), &FlightReplay::playingChanged, this, &WatchedVideo::save,
            Qt::ConnectionType(Qt::QueuedConnection | Qt::UniqueConnection));
    emit changed();
}

void WatchedVideo::takeMoment()
{
    constexpr std::int64_t longestStepUs = 1'500'000; // positions of a live flight come about once a second
    constexpr std::int64_t savedEveryUs = 3'000'000;
    const bool live = m_video->isLive();
    const bool counts = m_onScreen && m_video->isAtCursor()
        && (live ? !m_video->camera()->isFrozen()
                 : flight()->isPlaying() && flight()->playbackSpeed() <= kFastestSpeed);
    if (!counts) {
        save();
        return;
    }
    const std::int64_t nowUs = std::llround(std::max(flight()->positionS() - m_video->startS(), 0.0) * 1e6);
    const std::int64_t stepUs = nowUs - m_range.endUs;
    if (m_path != m_video->currentPath() || stepUs < 0 || stepUs > longestStepUs) {
        save();
        m_path = m_video->currentPath();
        m_range = {nowUs, nowUs};
    }
    m_startS = m_video->startS();
    m_range.endUs = nowUs;
    if (durationUs(m_range) >= savedEveryUs) {
        save();
        m_path = m_video->currentPath();
        m_range = {nowUs, nowUs};
    }
}

void WatchedVideo::save()
{
    if (!m_path.isEmpty() && durationUs(m_range) > 0 && notes())
        notes()->addWatched(m_path, m_startS, m_range);
    m_path.clear();
}

// The unsaved seconds belong to the flight that was open before.
void WatchedVideo::forget()
{
    m_path.clear();
}

void WatchedVideo::clear()
{
    forget();
    if (m_video && notes())
        notes()->clearWatched(m_video->currentPath());
}

void WatchedVideo::clearAll()
{
    forget();
    if (!m_video || !notes())
        return;
    for (const FlightNotes::Watched &watched : notes()->watched())
        notes()->clearWatched(watched.path);
}

std::vector<TimeRange> WatchedVideo::rangesOf(const QString &path) const
{
    const QList<FlightNotes::Watched> watched = notes() ? notes()->watched() : QList<FlightNotes::Watched>();
    const auto item = std::ranges::find(watched, path, &FlightNotes::Watched::path);
    return item == watched.end() ? std::vector<TimeRange>() : item->ranges;
}

QList<TimelineSpan> WatchedVideo::spans() const
{
    QList<TimelineSpan> spans;
    if (!m_video || !flight())
        return spans;
    for (const FlightVideo::Ready &video : m_video->readyVideos()) {
        for (const TimeRange &range : rangesOf(video.path)) {
            const double startS = std::max(video.startS + double(range.startUs) / 1e6, 0.0);
            const double endS = std::min(video.startS + double(range.endUs) / 1e6, flight()->durationS());
            if (startS < endS)
                spans.append({.name = QFileInfo(video.path).fileName(), .startS = startS, .endS = endS});
        }
    }
    return spans;
}

double WatchedVideo::part() const
{
    const double lengthS = m_video ? m_video->endS() - m_video->startS() : 0;
    if (lengthS <= 0)
        return 0;
    double watchedS = 0;
    for (const TimeRange &range : rangesOf(m_video->currentPath()))
        watchedS += double(durationUs(range)) / 1e6;
    return std::min(watchedS / lengthS, 1.0);
}

void WatchedVideo::showNext()
{
    constexpr double shortestS = 0.5; // the ends of a video are never hit exactly
    if (!m_video || !flight() || !flight()->isLoaded())
        return;
    save();
    const double fromS = std::max(m_video->startS(), 0.0);
    const double untilS = std::min(m_video->endS(), flight()->durationS());
    std::vector<double> gapsS;
    double watchedUntilS = fromS;
    for (const TimeRange &range : rangesOf(m_video->currentPath())) {
        if (m_video->startS() + double(range.startUs) / 1e6 - watchedUntilS > shortestS)
            gapsS.push_back(watchedUntilS);
        watchedUntilS = std::max(watchedUntilS, m_video->startS() + double(range.endUs) / 1e6);
    }
    if (untilS - watchedUntilS > shortestS)
        gapsS.push_back(watchedUntilS);
    if (gapsS.empty())
        return;
    const auto next = std::ranges::upper_bound(gapsS, flight()->positionS() + shortestS);
    flight()->seek(next == gapsS.end() ? gapsS.front() : *next);
}
