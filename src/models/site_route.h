// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/coverage_check.h"
#include "models/flight_plan.h"

#include <QGeoCoordinate>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

// Prepares a route that films an area, only its gaps or the ground along a line, with a camera
// looking straight down.
class SiteRoute : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The camera and the required detail.
    Q_PROPERTY(CoverageCheck *coverage READ coverage WRITE setCoverage NOTIFY changed REQUIRED)
    Q_PROPERTY(FlightPlan *plan READ plan WRITE setPlan NOTIFY changed REQUIRED)
    Q_PROPERTY(QList<QGeoCoordinate> area READ area WRITE setArea NOTIFY changed)
    // A road or a pipeline. Then the area is not used either.
    Q_PROPERTY(QList<QGeoCoordinate> line READ line WRITE setLine NOTIFY changed)
    // Of the coverage check. Then the area is not used.
    Q_PROPERTY(bool onlyGaps READ onlyGaps WRITE setOnlyGaps NOTIFY changed)
    Q_PROPERTY(double heightM READ heightM WRITE setHeightM NOTIFY changed)
    // Of neighbouring strips. Wind and GPS move the drone aside.
    Q_PROPERTY(int overlapPercent READ overlapPercent WRITE setOverlapPercent NOTIFY changed)

    Q_PROPERTY(double viewAngleDeg READ viewAngleDeg NOTIFY changed)
    // Of the ground in the picture, across the flight.
    Q_PROPERTY(double frameWidthM READ frameWidthM NOTIFY changed)
    Q_PROPERTY(double cmPerPixel READ cmPerPixel NOTIFY changed)
    Q_PROPERTY(bool detailed READ isDetailed NOTIFY changed)
    Q_PROPERTY(int stripCount READ stripCount NOTIFY changed)
    Q_PROPERTY(double lengthM READ lengthM NOTIFY changed)
    // More points than a route may have.
    Q_PROPERTY(bool tooLong READ isTooLong NOTIFY changed)
    // False when it is too long or there is nothing to film.
    Q_PROPERTY(bool possible READ isPossible NOTIFY changed)

public:
    using QObject::QObject;

    // Puts the route into the plan. The old one stays as a line.
    Q_INVOKABLE void apply();

    CoverageCheck *coverage() const { return m_coverage; }
    void setCoverage(CoverageCheck *coverage);
    FlightPlan *plan() const { return m_plan; }
    void setPlan(FlightPlan *plan);
    QList<QGeoCoordinate> area() const { return m_area; }
    void setArea(const QList<QGeoCoordinate> &area);
    QList<QGeoCoordinate> line() const { return m_line; }
    void setLine(const QList<QGeoCoordinate> &line);
    bool onlyGaps() const { return m_onlyGaps; }
    void setOnlyGaps(bool onlyGaps);
    double heightM() const { return m_heightM; }
    void setHeightM(double heightM);
    int overlapPercent() const { return m_overlapPercent; }
    void setOverlapPercent(int percent);

    double viewAngleDeg() const;
    double frameWidthM() const;
    double cmPerPixel() const;
    bool isDetailed() const;
    int stripCount() const { return int(m_path.size() / 2); }
    double lengthM() const;
    bool isTooLong() const { return m_tooLong; }
    bool isPossible() const { return !m_path.isEmpty(); }

signals:
    void changed();

private:
    void update();

    QPointer<CoverageCheck> m_coverage;
    QPointer<FlightPlan> m_plan;
    QList<QGeoCoordinate> m_area;
    QList<QGeoCoordinate> m_line;
    bool m_onlyGaps = false;
    double m_heightM = 40;
    int m_overlapPercent = 20;
    QList<QGeoCoordinate> m_path;
    bool m_tooLong = false;
};
