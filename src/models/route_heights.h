// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "analysis/route_clearance.h"
#include "models/flight_plan.h"
#include "models/flight_replay.h"
#include "models/ground_reader.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

// Height of the planned route above the ground.
class RouteHeights : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    Q_PROPERTY(FlightPlan *plan READ plan WRITE setPlan NOTIFY planChanged REQUIRED)
    Q_PROPERTY(QString elevationFolder READ elevationFolder WRITE setElevationFolder NOTIFY elevationFolderChanged)

    Q_PROPERTY(bool known READ isKnown NOTIFY changed)
    // The file that the folder should have for this route, but has not.
    Q_PROPERTY(QString missingFile READ missingFile NOTIFY changed)
    // The heights could not be loaded from the internet.
    Q_PROPERTY(bool notLoaded READ isNotLoaded NOTIFY changed)
    // A live drone shows where it took off. Otherwise it is assumed to be the first point.
    Q_PROPERTY(bool takeoffKnown READ isTakeoffKnown NOTIFY changed)
    // Above the ground, one for every point of the route.
    Q_PROPERTY(QList<double> pointsM READ pointsM NOTIFY changed)
    Q_PROPERTY(double lowestM READ lowestM NOTIFY changed)
    Q_PROPERTY(double highestM READ highestM NOTIFY changed)
    // What is wrong with these heights, for the user.
    Q_PROPERTY(QStringList problems READ problems NOTIFY changed)

public:
    explicit RouteHeights(QObject *parent = nullptr);

    // Writes the texts again in the current language.
    Q_INVOKABLE void retranslate() { emit changed(); }

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);
    FlightPlan *plan() const { return m_plan; }
    void setPlan(FlightPlan *plan);
    QString elevationFolder() const { return m_elevationFolder; }
    void setElevationFolder(const QString &folder);

    bool isKnown() const { return m_clearance.has_value(); }
    QString missingFile() const { return m_missingFile; }
    bool isNotLoaded() const { return m_ground.notLoaded; }
    bool isTakeoffKnown() const { return m_takeoff.has_value(); }
    QList<double> pointsM() const;
    double lowestM() const { return m_clearance ? m_clearance->lowest.heightM : 0; }
    double highestM() const { return m_clearance ? m_clearance->highest.heightM : 0; }
    QStringList problems() const;

signals:
    void flightChanged();
    void planChanged();
    void elevationFolderChanged();
    void changed();

private:
    void findTakeoff();
    void forgetGround();
    void update();

    QPointer<FlightReplay> m_flight;
    QPointer<FlightPlan> m_plan;
    QString m_elevationFolder;
    std::optional<groundseen::GeoPoint> m_takeoff;

    GroundReader m_reader;
    // The part of the ground that was read last, or is being read now.
    GroundRequest m_area;
    GroundResult m_ground; // empty until it is read
    QString m_missingFile;
    std::optional<groundseen::RouteClearance> m_clearance;
};
