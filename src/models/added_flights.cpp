// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/added_flights.h"

#include <QDateTime>
#include <QFileInfo>
#include <QFuture>
#include <QLocale>
#include <QPromise>
#include <QThreadPool>
#include <QTimeZone>

#include <algorithm>
#include <utility>

QString AddedFlights::Flight::name() const
{
    return QFileInfo(path).fileName();
}

QString AddedFlights::Flight::startText() const
{
    const auto range = vehicle() ? vehicle()->timeRange() : std::nullopt;
    if (!range)
        return {};
    return QLocale().toString(QDateTime::fromMSecsSinceEpoch(range->startUs / 1000, QTimeZone::UTC),
                              QStringLiteral("d MMM yyyy, HH:mm 'UTC'"));
}

void AddedFlights::setPaths(const QStringList &paths)
{
    std::vector<Flight> flights;
    for (const QString &path : paths) {
        const auto known = std::ranges::find(m_flights, path, &Flight::path);
        if (known == m_flights.end()) {
            flights.push_back({.path = path});
            read(path);
            continue;
        }
        flights.push_back(std::move(*known));
        // The user may have opened this flight meanwhile and changed something.
        if (flights.back().log)
            flights.back().camera = FlightNotes::savedCamera(flights.back().log->id);
    }
    m_flights = std::move(flights);
    emit changed();
}

bool AddedFlights::isReading() const
{
    return std::ranges::any_of(m_flights, [](const Flight &flight) { return flight.state == Reading; });
}

void AddedFlights::read(const QString &path)
{
    auto promise = std::make_shared<QPromise<LoadedFlight>>();
    promise->future().then(this, [this, path](QFuture<LoadedFlight> result) {
        const auto flight = std::ranges::find(m_flights, path, &Flight::path);
        if (flight == m_flights.end())
            return;
        flight->log = std::make_shared<const LoadedFlight>(result.takeResult());
        flight->camera = FlightNotes::savedCamera(flight->log->id);
        flight->state = flight->log->error.isEmpty() ? Counted : Unreadable;
        emit changed();
    });
    QThreadPool::globalInstance()->start([promise, path] {
        promise->start();
        promise->addResult(loadFlight(path));
        promise->finish();
    });
}
