// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/plan_exchange.h"

#include "mavlink/plan_items.h"

#include <vector>

using namespace groundseen;

PlanExchange::PlanExchange(QObject *parent) : QObject(parent) {}

void PlanExchange::setCommands(DroneCommands *commands)
{
    if (m_commands == commands)
        return;
    if (m_commands)
        m_commands->disconnect(this);
    m_commands = commands;
    if (m_commands) {
        connect(m_commands, &DroneCommands::linkChanged, this, &PlanExchange::followLink);
        // It may have lost the route.
        connect(m_commands, &DroneCommands::restarted, this, [this] {
            if (!isBusy())
                reset();
        });
    }
    emit commandsChanged();
    followLink();
}

void PlanExchange::followLink()
{
    if (m_link)
        m_link->disconnect(this);
    m_link = m_commands ? m_commands->link() : nullptr;
    if (m_link) {
        connect(m_link, &LiveLink::activeChanged, this, &PlanExchange::reset);
        connect(m_link, &LiveLink::received, this, &PlanExchange::receive);
    }
    reset();
}

void PlanExchange::setPlan(FlightPlan *plan)
{
    if (m_plan == plan)
        return;
    if (m_plan)
        m_plan->disconnect(this);
    m_plan = plan;
    if (m_plan) {
        connect(m_plan, &FlightPlan::routeChanged, this, [this] {
            m_routeInDrone = false;
            emit changed();
        });
    }
    emit planChanged();
    reset();
}

void PlanExchange::reset()
{
    m_transfer.cancel();
    m_action = Action::None;
    m_routeInDrone = false;
    emit changed();
}

bool PlanExchange::canStart() const
{
    return m_plan && m_link && m_commands->isEnabled() && !isBusy();
}

void PlanExchange::begin(Action action)
{
    m_action = action;
    m_skippedCount = 0;
    emit changed();
}

void PlanExchange::sendRoute()
{
    // A route that is being flown must not change under the drone.
    if (!canStart() || m_commands->isFlyingRoute() || m_plan->route().isEmpty())
        return;
    m_routeInDrone = false;
    m_transfer.startSending(MAV_MISSION_TYPE_MISSION, itemsOf(m_plan->plannedRoute()));
    begin(Action::SendRoute);
}

void PlanExchange::readRoute()
{
    if (!canStart())
        return;
    m_transfer.startReading(MAV_MISSION_TYPE_MISSION);
    begin(Action::ReadRoute);
}

void PlanExchange::sendFence()
{
    if (!canStart())
        return;
    std::vector<GeoPoint> corners;
    for (const QGeoCoordinate &corner : m_plan->fence())
        corners.push_back({corner.latitude(), corner.longitude()});
    m_transfer.startSending(MAV_MISSION_TYPE_FENCE, fenceItemsOf(corners));
    begin(Action::SendFence);
}

void PlanExchange::receive(const std::vector<ReceivedMessage> &messages, std::int64_t nowUs)
{
    if (!isBusy() || !m_link->flight())
        return;
    const int doneBefore = m_transfer.doneCount();
    const auto sendDue = [&] {
        if (const auto message = m_transfer.takeDue(nowUs))
            m_link->send(*message);
    };
    for (const ReceivedMessage &received : messages) {
        if (received.message.sysid == m_link->flight()->liveSystemId())
            m_transfer.onMessage(received.message);
    }
    sendDue();
    if (!isBusy())
        finish();
    if (!isBusy() || m_transfer.doneCount() != doneBefore)
        emit changed();
}

void PlanExchange::finish()
{
    if (m_transfer.state() != PlanState::Done)
        return;
    switch (m_action) {
    case Action::None:
        break;
    case Action::SendRoute:
        m_routeInDrone = true;
        break;
    case Action::ReadRoute: {
        const ReadRoute read = routeOf(m_transfer.items());
        m_plan->setPlannedRoute(read.route);
        m_skippedCount = read.skippedCount;
        m_routeInDrone = read.skippedCount == 0 && !read.route.points.empty() && m_plan->plannedRoute() == read.route;
        break;
    }
    case Action::SendFence:
        m_commands->setFenceActive(m_transfer.totalCount() > 0);
        break;
    }
}

bool PlanExchange::hasFailed() const
{
    return m_transfer.state() == PlanState::Rejected || m_transfer.state() == PlanState::NoAnswer
        || m_skippedCount > 0 || hasReadNothing();
}

bool PlanExchange::hasReadNothing() const
{
    // The home position alone is not a route.
    return m_transfer.state() == PlanState::Done && m_action == Action::ReadRoute && m_transfer.totalCount() < 2;
}

QString PlanExchange::statusText() const
{
    switch (m_transfer.state()) {
    case PlanState::Idle:
        return {};
    case PlanState::Running:
        return m_transfer.totalCount() == 0
            ? tr("Waiting for the drone…")
            : tr("Item %1 of %2…").arg(QString::number(m_transfer.doneCount()), QString::number(m_transfer.totalCount()));
    case PlanState::NoAnswer:
        return tr("No answer from the drone.");
    case PlanState::Rejected:
        return m_transfer.result() == MAV_MISSION_NO_SPACE ? tr("Refused: the drone has no room for so many points.")
                                                           : tr("Refused by the drone, reason %1.").arg(m_transfer.result());
    case PlanState::Done:
        break;
    }
    switch (m_action) {
    case Action::None:
        break;
    case Action::SendRoute:
        return tr("The route is stored in the drone.");
    case Action::ReadRoute:
        if (hasReadNothing())
            return tr("The drone has no route.");
        return m_skippedCount == 0
            ? tr("The route was read from the drone.")
            : tr("The route has %n command(s) that this program does not know. They are not shown.", "", m_skippedCount);
    case Action::SendFence:
        return m_transfer.totalCount() > 0 ? tr("The fence is stored in the drone.")
                                           : tr("The fence was removed from the drone.");
    }
    return {};
}
