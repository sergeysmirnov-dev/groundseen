// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_alerts.h"

#include <algorithm>

FlightAlerts::FlightAlerts(QObject *parent) : QObject(parent) {}

void FlightAlerts::setFlight(FlightReplay *flight)
{
    if (m_flight == flight)
        return;
    if (m_flight)
        m_flight->disconnect(this);
    m_flight = flight;
    if (m_flight) {
        connect(m_flight, &FlightReplay::flightChanged, this, &FlightAlerts::clear);
        connect(m_flight, &FlightReplay::eventsChanged, this, &FlightAlerts::update);
    }
    emit flightChanged();
    clear();
}

void FlightAlerts::close(int index)
{
    if (index < 0 || index >= m_alerts.size())
        return;
    m_alerts.removeAt(index);
    emit alertsChanged();
}

void FlightAlerts::closeAll()
{
    m_alerts.clear();
    emit alertsChanged();
}

void FlightAlerts::clear()
{
    m_seen.clear();
    closeAll();
    // The first data may already contain a warning.
    update();
}

void FlightAlerts::update()
{
    if (!m_flight)
        return;
    const QList<EventItem> events = m_flight->events();
    const auto keyOf = [](const EventItem &event) { return event.key; };

    // What is known about a warning grows: how long it lasted, how low the battery went.
    QList<EventItem> alerts;
    for (const EventItem &alert : std::as_const(m_alerts)) {
        const auto event = std::ranges::find(events, alert.key, keyOf);
        if (event != events.end())
            alerts.append(*event);
    }

    bool isNew = false;
    if (m_flight->isLive()) {
        for (const EventItem &event : events) {
            if (!event.warning || m_seen.contains(event.key))
                continue;
            m_seen.insert(event.key);
            alerts.prepend(event);
            isNew = true;
        }
    }
    if (alerts != m_alerts) {
        m_alerts = alerts;
        emit alertsChanged();
    }
    if (isNew)
        emit raised();
}
