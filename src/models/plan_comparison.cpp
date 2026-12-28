// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/plan_comparison.h"

#include "analysis/route_check.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace groundseen;

namespace {

constexpr double kUnknown = std::numeric_limits<double>::quiet_NaN();

// Messages carry rounded numbers.
bool isSame(const Route &a, const Route &b)
{
    return std::ranges::equal(a.points, b.points, [](const RoutePoint &one, const RoutePoint &other) {
        return std::abs(one.place.latitudeDeg - other.place.latitudeDeg) < 1e-6
            && std::abs(one.place.longitudeDeg - other.place.longitudeDeg) < 1e-6
            && std::abs(one.heightM - other.heightM) < 0.1;
    });
}

} // namespace

PlanComparison::PlanComparison(QObject *parent)
    : QObject(parent), m_farthestM(kUnknown), m_farthestS(kUnknown)
{
    // One change on the screen often sends several signals.
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(0);
    connect(&m_updateTimer, &QTimer::timeout, this, &PlanComparison::update);
}

void PlanComparison::setFlight(FlightReplay *flight)
{
    if (m_flight == flight)
        return;
    if (m_flight)
        m_flight->disconnect(this);
    m_flight = flight;
    if (m_flight)
        connect(m_flight, &FlightReplay::dataChanged, this, &PlanComparison::scheduleUpdate);
    emit flightChanged();
    scheduleUpdate();
}

void PlanComparison::setPlan(FlightPlan *plan)
{
    if (m_plan == plan)
        return;
    if (m_plan)
        m_plan->disconnect(this);
    m_plan = plan;
    if (m_plan) {
        connect(m_plan, &FlightPlan::routeChanged, this, &PlanComparison::scheduleUpdate);
        connect(m_plan, &FlightPlan::fenceChanged, this, &PlanComparison::scheduleUpdate);
    }
    emit planChanged();
    scheduleUpdate();
}

void PlanComparison::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    scheduleUpdate();
}

int PlanComparison::reachedCount() const
{
    return int(std::ranges::count(m_points, true, &FlownPointItem::reached));
}

void PlanComparison::takeRoute()
{
    if (!m_flight || !m_plan || !m_flight->recordedRoute())
        return;
    if (m_plan->route().size() > 1)
        m_plan->addLine(m_plan->routePath(), tr("Previous route"));
    m_plan->setPlannedRoute(m_flight->recordedRoute()->route);
}

void PlanComparison::scheduleUpdate()
{
    if (m_active)
        m_updateTimer.start();
}

void PlanComparison::update()
{
    m_points.clear();
    m_fenceExits.clear();
    m_farthestM = m_farthestS = kUnknown;
    m_canTakeRoute = false;
    if (m_plan && m_flight && m_flight->vehicle()) {
        const Route route = m_plan->plannedRoute();
        const RouteCheck check = checkRoute(*m_flight->vehicle(), route);
        for (const RoutePointCheck &point : check.points) {
            m_points.append({.reached = point.reached,
                             .distanceM = point.distanceM,
                             .heightM = point.heightM,
                             .timeS = m_flight->secondsAt(point.timestampUs)});
        }
        if (check.farthest) {
            m_farthestM = check.farthest->distanceM;
            m_farthestS = m_flight->secondsAt(check.farthest->timestampUs);
        }

        std::vector<GeoPoint> corners;
        for (const QGeoCoordinate &corner : m_plan->fence())
            corners.push_back({corner.latitude(), corner.longitude()});
        for (const TimeRange &exit : groundseen::fenceExits(*m_flight->vehicle(), corners)) {
            m_fenceExits.append(
                {.startS = m_flight->secondsAt(exit.startUs), .endS = m_flight->secondsAt(exit.endUs)});
        }

        if (const std::optional<ReadRoute> &recorded = m_flight->recordedRoute()) {
            m_canTakeRoute = !isSame(route, recorded->route);
        }
    }
    emit resultChanged();
}
