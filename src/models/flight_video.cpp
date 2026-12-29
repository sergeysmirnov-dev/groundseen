// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_video.h"

#include "models/video_telemetry.h"

#include <algorithm>
#include <cmath>
#include <optional>

FlightVideo::FlightVideo(QObject *parent) : QObject(parent) {}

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
        connect(m_notes, &FlightNotes::videoChanged, this, &FlightVideo::follow);
        const auto followFlight = [this] {
            if (flight())
                connect(flight(), &FlightReplay::positionChanged, this, &FlightVideo::movePlayer, Qt::UniqueConnection);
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
    if (m_player)
        connect(m_player, &VideoPlayer::stateChanged, this, &FlightVideo::align);
    emit playerChanged();
    follow();
}

void FlightVideo::open(const QUrl &file)
{
    if (m_notes && flight() && flight()->isLoaded())
        m_notes->setVideo({.path = file.toLocalFile()});
}

void FlightVideo::close()
{
    if (m_notes)
        m_notes->setVideo({});
}

void FlightVideo::alignAgain()
{
    if (m_notes)
        m_notes->setVideo({.path = m_notes->video().path});
}

void FlightVideo::setStartS(double startS)
{
    if (!m_notes || name().isEmpty() || !std::isfinite(startS))
        return;
    m_notes->setVideo({.path = m_notes->video().path, .startS = startS});
}

double FlightVideo::endS() const
{
    return m_startS + (m_player ? m_player->durationS() : 0);
}

QList<TimelineSpan> FlightVideo::spans() const
{
    if (!m_player || !m_player->isLoaded() || !flight())
        return {};
    const double startS = std::max(m_startS, 0.0);
    const double lastS = std::min(endS(), flight()->durationS());
    return startS < lastS ? QList<TimelineSpan>{{.name = name(), .startS = startS, .endS = lastS}}
                          : QList<TimelineSpan>();
}

QSize FlightVideo::pictureSize() const
{
    return m_player && m_player->isLoaded() ? m_player->index()->pictureSize : QSize();
}

bool FlightVideo::isOwn() const
{
    return flight() && m_player && !flight()->ownVideo().path.isEmpty()
        && m_player->source() == QUrl::fromLocalFile(flight()->ownVideo().path);
}

void FlightVideo::follow()
{
    if (!m_player || !flight())
        return;
    const QString path = m_notes->video().path;
    const LoadedVideo own = flight()->ownVideo();
    const bool isOwn = path.isEmpty() || path == own.path;
    const QString wanted = isOwn ? own.path : path;
    const QUrl source = wanted.isEmpty() ? QUrl() : QUrl::fromLocalFile(wanted);
    if (m_player->source() != source) {
        m_player->open(source, isOwn ? own.index : nullptr);
        emit nameChanged();
    }
    align();
}

void FlightVideo::align()
{
    m_startS = 0;
    m_alignment = Unknown;
    if (m_player && m_player->isLoaded() && flight() && flight()->isLoaded()) {
        const double byHandS = m_notes->video().startS;
        // A time that has nothing to do with this flight comes from a clock that was not set.
        const auto fits = [this](const std::optional<std::int64_t> &timestampUs) {
            if (!timestampUs)
                return false;
            m_startS = flight()->secondsAt(*timestampUs);
            return m_startS < flight()->durationS() && m_startS + m_player->durationS() > 0;
        };
        if (std::isfinite(byHandS)) {
            m_startS = byHandS;
            m_alignment = ByHand;
        } else if (isOwn() || fits(firstPictureUs(*m_player->index()))) {
            if (isOwn())
                m_startS = flight()->secondsAt(flight()->ownVideo().startUs);
            m_alignment = FromTelemetry;
        } else if (fits(m_player->index()->createdUs)) {
            m_alignment = FromFile;
        } else {
            m_startS = 0;
        }
    }
    emit videoChanged();
    movePlayer();
}

void FlightVideo::movePlayer()
{
    bool atCursor = false;
    if (m_player && m_player->isLoaded() && flight() && flight()->isLoaded()) {
        const double timeS = flight()->positionS() - m_startS;
        atCursor = timeS >= 0 && timeS <= m_player->durationS();
        if (atCursor)
            m_player->setTimeS(timeS);
    }
    if (m_atCursor == atCursor)
        return;
    m_atCursor = atCursor;
    emit cursorChanged();
}
