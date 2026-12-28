// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_notes.h"
#include "models/flight_plan.h"
#include "models/geo_file.h"

#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// Exchanges everything drawn on the map with other programs: the plan, the site and the
// markers of the open flight.
class PlanFiles : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightPlan *plan MEMBER m_plan NOTIFY changed REQUIRED)
    Q_PROPERTY(FlightNotes *notes MEMBER m_notes NOTIFY changed REQUIRED)

public:
    explicit PlanFiles(QObject *parent = nullptr);

    // Both return what happened, for the user. The format follows the name of the file.
    Q_INVOKABLE QString save(const QUrl &file) const;
    // Only adds: a route, a fence or a site that is already there stays, and the one from the
    // file becomes a line.
    Q_INVOKABLE QString open(const QUrl &file);

signals:
    void changed();
    // For showing the new shapes on the map.
    void opened(const QList<QGeoCoordinate> &path);

private:
    QList<GeoShape> shapes() const;
    bool hasFlight() const;

    QPointer<FlightPlan> m_plan;
    QPointer<FlightNotes> m_notes;
};
