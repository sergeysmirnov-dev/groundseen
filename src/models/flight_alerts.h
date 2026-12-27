// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_replay.h"
#include "models/timeline_items.h"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QtQml/qqmlregistration.h>

// Warnings of a live flight. They stay on the screen until the operator closes them, also
// when the problem is over: a short loss of GPS is easy to miss.
class FlightAlerts : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    // The newest first.
    Q_PROPERTY(QList<EventItem> alerts READ alerts NOTIFY alertsChanged)

public:
    explicit FlightAlerts(QObject *parent = nullptr);

    Q_INVOKABLE void close(int index);
    Q_INVOKABLE void closeAll();

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);
    QList<EventItem> alerts() const { return m_alerts; }

signals:
    void flightChanged();
    void alertsChanged();
    void raised(); // a new warning

private:
    void clear();
    void update();

    QPointer<FlightReplay> m_flight;
    QList<EventItem> m_alerts;
    QSet<QString> m_seen; // also the closed ones
};
