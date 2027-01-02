// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/recording_space.h"

#include "video/live_video.h"

#include <QDirIterator>
#include <QFileInfo>
#include <QStorageInfo>

#include <algorithm>

RecordingSpace::RecordingSpace(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(10'000);
    connect(&m_timer, &QTimer::timeout, this, &RecordingSpace::refresh);
}

void RecordingSpace::setFolder(const QString &folder)
{
    if (m_folder == folder)
        return;
    m_folder = folder;
    emit folderChanged();
    refresh();
}

void RecordingSpace::setWatching(bool watching)
{
    if (isWatching() == watching)
        return;
    if (watching)
        m_timer.start();
    else
        m_timer.stop();
    emit watchingChanged();
    refresh();
}

RecordingSpace::State RecordingSpace::stateOf(qint64 freeBytes, int minutesLeft)
{
    constexpr int lowMinutes = 30;
    if (freeBytes < LiveVideo::leastFreeBytes)
        return Full;
    // Before the first minute of a recording nobody knows how fast it grows.
    const bool isLow = minutesLeft >= 0 ? minutesLeft < lowMinutes : freeBytes < 2 * LiveVideo::leastFreeBytes;
    return isLow ? Low : Enough;
}

int RecordingSpace::minutesFor(qint64 bytes) const
{
    constexpr double shortestS = 10; // the first seconds say little
    const QList<FlightVideo::Ready> videos = m_video ? m_video->readyVideos() : QList<FlightVideo::Ready>();
    const auto growing = std::ranges::find(videos, true, &FlightVideo::Ready::growing);
    if (growing == videos.end())
        return -1;
    const double lengthS = double(growing->index->durationUs) / 1e6;
    const auto recorded = double(QFileInfo(growing->path).size());
    if (lengthS < shortestS || recorded <= 0)
        return -1;
    return int(std::min(double(std::max<qint64>(bytes, 0)) / (recorded / lengthS) / 60, 1e6));
}

void RecordingSpace::refresh()
{
    // The folder is made with the first recording, its disk is there before.
    QString existing = m_folder;
    while (!existing.isEmpty() && !QFileInfo::exists(existing) && QFileInfo(existing).path() != existing)
        existing = QFileInfo(existing).path();
    const QStorageInfo disk(existing);
    if (!disk.isValid())
        return;
    m_freeBytes = disk.bytesAvailable();
    m_usedBytes = 0;
    QDirIterator files(m_folder, {QStringLiteral("*.ts"), QStringLiteral("*.tlog")}, QDir::Files);
    while (files.hasNext())
        m_usedBytes += files.nextFileInfo().size();
    m_minutesLeft = minutesFor(m_freeBytes - LiveVideo::leastFreeBytes);
    m_state = stateOf(m_freeBytes, m_minutesLeft);
    emit changed();
}
