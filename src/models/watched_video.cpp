// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/watched_video.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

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
    const auto begin = [&] {
        save();
        m_path = m_video->currentPath();
        m_startS = m_video->startS();
        m_range = {nowUs, nowUs};
        emit changed();
    };
    if (m_path != m_video->currentPath() || stepUs < 0 || stepUs > longestStepUs)
        begin();
    m_startS = m_video->startS();
    m_range.endUs = nowUs;
    if (durationUs(m_range) >= savedEveryUs)
        begin();
}

void WatchedVideo::save()
{
    if (m_path.isEmpty())
        return;
    const QString path = std::exchange(m_path, {});
    if (durationUs(m_range) > 0 && notes())
        notes()->addWatched(path, m_startS, m_range);
    emit changed();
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

double WatchedVideo::newestStartS() const
{
    return m_path.isEmpty() ? std::numeric_limits<double>::quiet_NaN()
                            : std::max(m_startS + double(m_range.startUs) / 1e6, 0.0);
}

std::vector<TimeRange> WatchedVideo::gaps() const
{
    // The ends of a video are never hit exactly, and a camera shows its first picture a little late.
    constexpr std::int64_t shortestUs = 1'000'000;
    std::vector<TimeRange> watched = rangesOf(m_video->currentPath());
    if (m_path == m_video->currentPath())
        watched.insert(std::ranges::upper_bound(watched, m_range.startUs, {}, &TimeRange::startUs), m_range);
    // The video may be longer than the flight.
    const std::int64_t endUs = std::llround((std::min(m_video->endS(), flight()->durationS()) - m_video->startS()) * 1e6);
    watched.push_back({endUs, endUs});
    std::vector<TimeRange> gaps;
    std::int64_t watchedUntilUs = std::llround(std::max(-m_video->startS(), 0.0) * 1e6);
    for (const TimeRange &range : watched) {
        if (range.startUs - watchedUntilUs > shortestUs)
            gaps.push_back({watchedUntilUs, range.startUs});
        watchedUntilUs = std::max(watchedUntilUs, range.endUs);
    }
    return gaps;
}

double WatchedVideo::part() const
{
    const double lengthS = m_video ? m_video->endS() - m_video->startS() : 0;
    if (lengthS <= 0 || !flight())
        return 0;
    double leftS = 0;
    for (const TimeRange &gap : gaps())
        leftS += double(durationUs(gap)) / 1e6;
    return std::clamp(1 - leftS / lengthS, 0.0, 1.0);
}

void WatchedVideo::showNext()
{
    if (!m_video || !flight() || !flight()->isLoaded())
        return;
    save();
    constexpr double beyondCursorS = 0.5;
    const std::vector<TimeRange> gaps = this->gaps();
    if (gaps.empty())
        return;
    const auto startOf = [this](const TimeRange &gap) { return m_video->startS() + double(gap.startUs) / 1e6; };
    const auto next = std::ranges::upper_bound(gaps, flight()->positionS() + beyondCursorS, {}, startOf);
    flight()->seek(startOf(next == gaps.end() ? gaps.front() : *next));
}
