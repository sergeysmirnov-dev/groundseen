// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/route_heights.h"

#include "core/flight_summary.h"

#include <algorithm>

using namespace groundseen;

namespace {

// Elevation files are wrong by several metres, and trees are higher.
constexpr double kMinimumM = 15;

} // namespace

RouteHeights::RouteHeights(QObject *parent) : QObject(parent)
{
    connect(&m_reader, &GroundReader::finished, this, [this](const GroundResult &result) {
        m_ground = result;
        update();
    });
}

void RouteHeights::setFlight(FlightReplay *flight)
{
    if (m_flight == flight)
        return;
    if (m_flight)
        m_flight->disconnect(this);
    m_flight = flight;
    if (m_flight) {
        connect(m_flight, &FlightReplay::dataChanged, this, &RouteHeights::findTakeoff);
        connect(m_flight, &FlightReplay::liveChanged, this, &RouteHeights::findTakeoff);
    }
    emit flightChanged();
    findTakeoff();
}

void RouteHeights::setPlan(FlightPlan *plan)
{
    if (m_plan == plan)
        return;
    if (m_plan)
        m_plan->disconnect(this);
    m_plan = plan;
    if (m_plan) {
        connect(m_plan, &FlightPlan::routeChanged, this, &RouteHeights::update);
        connect(m_plan, &FlightPlan::heightLimitMChanged, this, &RouteHeights::changed);
    }
    emit planChanged();
    update();
}

void RouteHeights::setElevationFolder(const QString &folder)
{
    if (m_elevationFolder == folder)
        return;
    m_elevationFolder = folder;
    emit elevationFolderChanged();
    forgetGround();
    update();
}

QList<double> RouteHeights::pointsM() const
{
    return m_clearance ? QList<double>(m_clearance->pointsM.begin(), m_clearance->pointsM.end()) : QList<double>();
}

QStringList RouteHeights::problems() const
{
    QStringList problems;
    if (!m_clearance)
        return problems;
    const auto metres = [](double heightM) { return QString::number(qRound(heightM)); };
    const Clearance &lowest = m_clearance->lowest;
    if (lowest.heightM <= 0)
        problems.append(tr("The route runs into the ground on the way to point %1.").arg(lowest.toPoint + 1));
    else if (lowest.heightM < kMinimumM)
        problems.append(tr("Only %1 m above the ground on the way to point %2.")
                            .arg(metres(lowest.heightM), QString::number(lowest.toPoint + 1)));
    const Clearance &highest = m_clearance->highest;
    if (m_plan && highest.heightM > m_plan->heightLimitM())
        problems.append(tr("%1 m above the ground on the way to point %2, your limit is %3 m.")
                            .arg(metres(highest.heightM), QString::number(highest.toPoint + 1),
                                 QString::number(m_plan->heightLimitM())));
    return problems;
}

void RouteHeights::findTakeoff()
{
    // An old recording says nothing about the next flight.
    const bool isLive = m_flight && m_flight->isLive() && m_flight->vehicle();
    const std::optional<GeoPoint> takeoff = isLive ? takeoffPlace(*m_flight->vehicle()) : std::nullopt;
    if (m_takeoff == takeoff)
        return;
    m_takeoff = takeoff;
    update();
}

void RouteHeights::forgetGround()
{
    m_reader.cancel();
    m_area = {};
    m_ground = {};
}

void RouteHeights::update()
{
    m_clearance.reset();
    m_missingFile.clear();
    const Route route = m_plan ? m_plan->plannedRoute() : Route();
    if (m_elevationFolder.isEmpty() || route.points.empty()) {
        emit changed();
        return;
    }

    std::vector<GeoPoint> places;
    for (const RoutePoint &point : route.points)
        places.push_back(point.place);
    if (m_takeoff)
        places.push_back(*m_takeoff);
    const auto isRead = [this](const GeoPoint &place) {
        const GroundPoint point = m_area.frame.toGround(place);
        return point.eastM >= m_area.southWest.eastM && point.eastM <= m_area.northEast.eastM
            && point.northM >= m_area.southWest.northM && point.northM <= m_area.northEast.northM;
    };
    if (!std::ranges::all_of(places, isRead)) {
        forgetGround();
        m_area = {.folder = m_elevationFolder, .frame = LocalFrame(places.front()), .takeoff = places.front()};
        for (const GeoPoint &place : places) {
            const GroundPoint point = m_area.frame.toGround(place);
            m_area.southWest = {std::min(m_area.southWest.eastM, point.eastM),
                                std::min(m_area.southWest.northM, point.northM)};
            m_area.northEast = {std::max(m_area.northEast.eastM, point.eastM),
                                std::max(m_area.northEast.northM, point.northM)};
        }
        m_reader.request(m_area);
    } else if (m_ground.ground) {
        m_missingFile = m_ground.missingFile;
        if (!m_ground.ground->isFlat())
            m_clearance = clearanceOf(route, m_takeoff, m_area.frame, *m_ground.ground);
    }
    emit changed();
}
