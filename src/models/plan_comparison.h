// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_plan.h"
#include "models/flight_replay.h"
#include "models/timeline_items.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

struct FlownPointItem {
    Q_GADGET
    QML_VALUE_TYPE(flownPointItem)
    Q_PROPERTY(bool reached MEMBER reached)
    Q_PROPERTY(double distanceM MEMBER distanceM)
    Q_PROPERTY(double heightM MEMBER heightM)
    Q_PROPERTY(double timeS MEMBER timeS)

public:
    bool reached = false;
    double distanceM = 0; // over the ground, when the drone was closest
    double heightM = 0; // at that moment
    double timeS = 0;

    bool operator==(const FlownPointItem &) const = default;
};

// How the open flight followed the plan on the screen.
class PlanComparison : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    Q_PROPERTY(FlightPlan *plan READ plan WRITE setPlan NOTIFY planChanged REQUIRED)
    // Nothing is calculated while nobody looks.
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)

    // One for every point of the route, empty when there is nothing to compare.
    Q_PROPERTY(QList<FlownPointItem> points READ points NOTIFY resultChanged)
    Q_PROPERTY(int reachedCount READ reachedCount NOTIFY resultChanged)
    // NaN when fewer than two points were reached.
    Q_PROPERTY(double farthestM READ farthestM NOTIFY resultChanged)
    Q_PROPERTY(double farthestS READ farthestS NOTIFY resultChanged)
    Q_PROPERTY(QList<TimelineSpan> fenceExits READ fenceExits NOTIFY resultChanged)

    // The recording contains a route, and it is not the one on the screen.
    Q_PROPERTY(bool canTakeRoute READ canTakeRoute NOTIFY resultChanged)

public:
    explicit PlanComparison(QObject *parent = nullptr);

    // Puts the route from the recording into the plan. The old one stays as a line.
    Q_INVOKABLE void takeRoute();

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);
    FlightPlan *plan() const { return m_plan; }
    void setPlan(FlightPlan *plan);
    bool isActive() const { return m_active; }
    void setActive(bool active);

    QList<FlownPointItem> points() const { return m_points; }
    int reachedCount() const;
    double farthestM() const { return m_farthestM; }
    double farthestS() const { return m_farthestS; }
    QList<TimelineSpan> fenceExits() const { return m_fenceExits; }
    bool canTakeRoute() const { return m_canTakeRoute; }

signals:
    void flightChanged();
    void planChanged();
    void activeChanged();
    void resultChanged();

private:
    void scheduleUpdate();
    void update();

    QPointer<FlightReplay> m_flight;
    QPointer<FlightPlan> m_plan;
    bool m_active = true;
    QTimer m_updateTimer;
    QList<FlownPointItem> m_points;
    double m_farthestM;
    double m_farthestS;
    QList<TimelineSpan> m_fenceExits;
    bool m_canTakeRoute = false;
};
