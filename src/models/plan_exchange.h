// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mavlink/plan_transfer.h"
#include "models/drone_commands.h"
#include "models/flight_plan.h"

#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

// Moves the plan between the screen and the drone. Works only while commands are turned on.
class PlanExchange : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(DroneCommands *commands READ commands WRITE setCommands NOTIFY commandsChanged REQUIRED)
    Q_PROPERTY(FlightPlan *plan READ plan WRITE setPlan NOTIFY planChanged REQUIRED)

    Q_PROPERTY(bool busy READ isBusy NOTIFY changed)
    // The drone has exactly the route that is on the screen.
    Q_PROPERTY(bool routeInDrone READ isRouteInDrone NOTIFY changed)
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(bool failed READ hasFailed NOTIFY changed)

public:
    explicit PlanExchange(QObject *parent = nullptr);

    Q_INVOKABLE void sendRoute();
    // Replaces the route on the screen.
    Q_INVOKABLE void readRoute();
    // Also turns the fence on, or off when there is none in the plan.
    Q_INVOKABLE void sendFence();

    DroneCommands *commands() const { return m_commands; }
    void setCommands(DroneCommands *commands);
    FlightPlan *plan() const { return m_plan; }
    void setPlan(FlightPlan *plan);
    bool isBusy() const { return m_transfer.state() == groundseen::PlanState::Running; }
    bool isRouteInDrone() const { return m_routeInDrone; }
    QString statusText() const;
    bool hasFailed() const;

signals:
    void commandsChanged();
    void planChanged();
    void changed();

private:
    enum class Action { None, SendRoute, ReadRoute, SendFence };

    void followLink();
    void reset();
    bool canStart() const;
    bool hasReadNothing() const;
    void begin(Action action);
    void receive(const std::vector<groundseen::ReceivedMessage> &messages, std::int64_t nowUs);
    void finish();

    QPointer<DroneCommands> m_commands;
    QPointer<LiveLink> m_link; // the one we listen to
    QPointer<FlightPlan> m_plan;
    groundseen::PlanTransfer m_transfer;
    Action m_action = Action::None;
    bool m_routeInDrone = false;
    int m_skippedCount = 0;
};
