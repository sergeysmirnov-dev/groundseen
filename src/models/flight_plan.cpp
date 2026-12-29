// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_plan.h"

#include "core/area.h"
#include "models/json_file.h"

#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace groundseen;

namespace {

constexpr double kMinHeightM = 2;
constexpr double kMaxHeightM = 1'000;
constexpr double kMaxSpeedMps = 30;

QString filePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/plan.json");
}

double validHeight(double heightM)
{
    return std::isfinite(heightM) ? std::clamp(heightM, kMinHeightM, kMaxHeightM) : kMinHeightM;
}

double validSpeed(double speedMps)
{
    return std::isfinite(speedMps) ? std::clamp(speedMps, 0.0, kMaxSpeedMps) : 0;
}

double lengthOf(const QList<QGeoCoordinate> &path)
{
    double lengthM = 0;
    for (qsizetype i = 1; i < path.size(); ++i)
        lengthM += path[i - 1].distanceTo(path[i]);
    return lengthM;
}

LocalFrame frameAt(const QGeoCoordinate &origin)
{
    return LocalFrame({origin.latitude(), origin.longitude()});
}

std::vector<GroundPoint> cornersOf(const QList<QGeoCoordinate> &path, const LocalFrame &frame)
{
    std::vector<GroundPoint> corners;
    for (const QGeoCoordinate &corner : path)
        corners.push_back(frame.toGround({corner.latitude(), corner.longitude()}));
    return corners;
}

QList<QGeoCoordinate> wayBetween(const QGeoCoordinate &from, const QGeoCoordinate &to)
{
    // The open flight may be from another town than the plan.
    constexpr double farthestM = 20'000;
    if (!from.isValid() || !to.isValid() || from.distanceTo(to) > farthestM)
        return {};
    return {from, to};
}

QString listOf(const QList<int> &numbers)
{
    QStringList texts;
    for (const int number : numbers)
        texts.append(QString::number(number));
    return texts.join(QStringLiteral(", "));
}

} // namespace

double PlanLineItem::lengthM() const
{
    return lengthOf(path) + (closed && !path.isEmpty() ? path.last().distanceTo(path.first()) : 0);
}

double PlanLineItem::areaM2() const
{
    return closed && path.size() > 2 ? sizeM2Of(cornersOf(path, frameAt(path.first()))) : 0;
}

QGeoCoordinate PlanLineItem::namePlace() const
{
    if (path.isEmpty())
        return {};
    if (closed && path.size() > 2) {
        const LocalFrame frame = frameAt(path.first());
        const GeoPoint place = frame.toGeo(namePlaceOf(cornersOf(path, frame)));
        return QGeoCoordinate(place.latitudeDeg, place.longitudeDeg);
    }
    double restM = lengthOf(path) / 2;
    for (qsizetype i = 1; i < path.size(); ++i) {
        const double stepM = path[i - 1].distanceTo(path[i]);
        if (stepM > 0 && restM <= stepM) {
            const double share = restM / stepM;
            return QGeoCoordinate(std::lerp(path[i - 1].latitude(), path[i].latitude(), share),
                                  std::lerp(path[i - 1].longitude(), path[i].longitude(), share));
        }
        restM -= stepM;
    }
    return path.first();
}

FlightPlan::FlightPlan(QObject *parent) : QObject(parent)
{
    connect(this, &FlightPlan::routeChanged, this, &FlightPlan::waysChanged);
    connect(this, &FlightPlan::waysChanged, this, &FlightPlan::updateProblems);
    connect(this, &FlightPlan::fenceChanged, this, &FlightPlan::updateProblems);
    connect(this, &FlightPlan::heightLimitMChanged, this, &FlightPlan::updateProblems);
    load();
    updateProblems();
    connect(this, &FlightPlan::routeChanged, this, &FlightPlan::save);
    connect(this, &FlightPlan::fenceChanged, this, &FlightPlan::save);
    connect(this, &FlightPlan::linesChanged, this, &FlightPlan::save);
}

QList<QGeoCoordinate> FlightPlan::routePath() const
{
    QList<QGeoCoordinate> path;
    for (const RoutePointItem &point : m_route)
        path.append(point.coordinate);
    return path;
}

void FlightPlan::setRoutePath(const QList<QGeoCoordinate> &path)
{
    QList<RoutePointItem> route;
    for (const QGeoCoordinate &coordinate : path.first(std::min(path.size(), kMaxPoints))) {
        const qsizetype i = route.size();
        const bool same = i < m_route.size() && m_route[i].coordinate == coordinate;
        route.append({.coordinate = coordinate, .heightM = same ? m_route[i].heightM : m_heightM});
    }
    if (m_route == route)
        return;
    m_route = route;
    emit routeChanged();
}

void FlightPlan::movePoint(int index, const QGeoCoordinate &coordinate)
{
    if (index < 0 || index >= m_route.size() || !coordinate.isValid())
        return;
    m_route[index].coordinate = QGeoCoordinate(coordinate.latitude(), coordinate.longitude());
    emit routeChanged();
}

void FlightPlan::setPointHeight(int index, double heightM)
{
    if (index < 0 || index >= m_route.size() || m_route[index].heightM == validHeight(heightM))
        return;
    m_route[index].heightM = validHeight(heightM);
    emit routeChanged();
}

void FlightPlan::removePoint(int index)
{
    if (index < 0 || index >= m_route.size())
        return;
    m_route.removeAt(index);
    emit routeChanged();
}

void FlightPlan::keepRouteAsLine()
{
    if (m_route.size() > 1)
        addLine(routePath(), tr("Previous route"));
}

void FlightPlan::clearRoute()
{
    setRoutePath({});
}

void FlightPlan::setHeightM(double heightM)
{
    m_heightM = validHeight(heightM);
    for (RoutePointItem &point : m_route)
        point.heightM = m_heightM;
    emit routeChanged();
}

void FlightPlan::setSpeedMps(double speedMps)
{
    if (m_speedMps == validSpeed(speedMps))
        return;
    m_speedMps = validSpeed(speedMps);
    emit routeChanged();
}

void FlightPlan::setReturnsHome(bool returnsHome)
{
    if (m_returnsHome == returnsHome)
        return;
    m_returnsHome = returnsHome;
    emit routeChanged();
}

double FlightPlan::lengthM() const
{
    return lengthOf(routePath()) + lengthOf(wayThere()) + lengthOf(wayBack());
}

void FlightPlan::setStart(const QGeoCoordinate &start)
{
    if (m_start == start)
        return;
    m_start = start;
    emit waysChanged();
}

void FlightPlan::setHome(const QGeoCoordinate &home)
{
    if (m_home == home)
        return;
    m_home = home;
    emit waysChanged();
}

QList<QGeoCoordinate> FlightPlan::wayThere() const
{
    return m_route.isEmpty() ? QList<QGeoCoordinate>() : wayBetween(m_start, m_route.first().coordinate);
}

QList<QGeoCoordinate> FlightPlan::wayBack() const
{
    return m_route.isEmpty() || !m_returnsHome ? QList<QGeoCoordinate>()
                                               : wayBetween(m_route.last().coordinate, m_home);
}

void FlightPlan::setFence(const QList<QGeoCoordinate> &corners)
{
    const QList<QGeoCoordinate> fence = corners.size() < 3 ? QList<QGeoCoordinate>() : corners;
    if (m_fence == fence)
        return;
    m_fence = fence;
    emit fenceChanged();
}

void FlightPlan::addLine(const QList<QGeoCoordinate> &path, const QString &name, bool closed)
{
    QString used = name.trimmed();
    for (qsizetype number = 1; used.isEmpty(); ++number) {
        const QString next = (closed ? tr("Area %1") : tr("Line %1")).arg(number);
        if (std::ranges::none_of(m_lines, [&next](const PlanLineItem &line) { return line.name == next; }))
            used = next;
    }
    addLines({{.name = used, .path = path, .closed = closed}});
}

void FlightPlan::addLines(const QList<PlanLineItem> &lines)
{
    const qsizetype countBefore = m_lines.size();
    for (const PlanLineItem &line : lines) {
        if (line.path.size() >= (line.closed ? 3 : 2))
            m_lines.append({.name = line.name.trimmed(), .path = line.path, .closed = line.closed});
    }
    if (m_lines.size() != countBefore)
        emit linesChanged();
}

void FlightPlan::renameLine(int index, const QString &name)
{
    if (index < 0 || index >= m_lines.size() || m_lines[index].name == name.trimmed())
        return;
    m_lines[index].name = name.trimmed();
    emit linesChanged();
}

void FlightPlan::closeLine(int index)
{
    if (index < 0 || index >= m_lines.size() || m_lines[index].closed || m_lines[index].path.size() < 3)
        return;
    m_lines[index].closed = true;
    emit linesChanged();
}

void FlightPlan::removeLine(int index)
{
    if (index < 0 || index >= m_lines.size())
        return;
    m_lines.removeAt(index);
    emit linesChanged();
}

void FlightPlan::setHeightLimitM(int heightM)
{
    if (m_heightLimitM == heightM)
        return;
    m_heightLimitM = heightM;
    emit heightLimitMChanged();
}

Route FlightPlan::plannedRoute() const
{
    Route route{.speedMps = m_speedMps, .returnsHome = m_returnsHome};
    for (const RoutePointItem &point : m_route) {
        route.points.push_back({.place = {point.coordinate.latitude(), point.coordinate.longitude()},
                                .heightM = point.heightM});
    }
    return route;
}

void FlightPlan::setPlannedRoute(const Route &route)
{
    m_route.clear();
    for (const RoutePoint &point : route.points) {
        const QGeoCoordinate coordinate(point.place.latitudeDeg, point.place.longitudeDeg);
        if (coordinate.isValid() && m_route.size() < kMaxPoints)
            m_route.append({.coordinate = coordinate, .heightM = validHeight(point.heightM)});
    }
    if (!m_route.isEmpty())
        m_heightM = m_route.last().heightM;
    m_speedMps = validSpeed(route.speedMps);
    m_returnsHome = route.returnsHome;
    emit routeChanged();
}

void FlightPlan::updateProblems()
{
    QList<int> tooHigh;
    for (qsizetype i = 0; i < m_route.size(); ++i) {
        if (m_route[i].heightM > m_heightLimitM)
            tooHigh.append(int(i) + 1);
    }

    QList<int> outside;
    QList<int> crossing;
    bool homeOutside = false;
    bool wayThereCrosses = false;
    bool wayBackCrosses = false;
    if (!m_fence.isEmpty()) {
        const LocalFrame frame({m_fence.first().latitude(), m_fence.first().longitude()});
        const auto toGround = [&frame](const QGeoCoordinate &coordinate) {
            return frame.toGround({coordinate.latitude(), coordinate.longitude()});
        };
        std::vector<GroundPoint> area;
        for (const QGeoCoordinate &corner : std::as_const(m_fence))
            area.push_back(toGround(corner));
        bool wasInside = false;
        for (qsizetype i = 0; i < m_route.size(); ++i) {
            const GroundPoint point = toGround(m_route[i].coordinate);
            const bool inside = contains(area, point);
            if (!inside)
                outside.append(int(i) + 1);
            else if (wasInside && !containsLine(area, toGround(m_route[i - 1].coordinate), point))
                crossing.append(int(i));
            wasInside = inside;
        }

        const QList<QGeoCoordinate> there = wayThere();
        const QList<QGeoCoordinate> back = wayBack();
        const auto crosses = [&](const QList<QGeoCoordinate> &way) {
            return !way.isEmpty() && !containsLine(area, toGround(way.first()), toGround(way.last()));
        };
        homeOutside = (!there.isEmpty() && there.first() == m_home && !contains(area, toGround(m_home)))
            || (!back.isEmpty() && !contains(area, toGround(m_home)));
        // A route point outside is already in the list.
        wayThereCrosses = !homeOutside && !outside.contains(1) && crosses(there);
        wayBackCrosses = !homeOutside && !outside.contains(int(m_route.size())) && crosses(back);
    }

    QStringList problems;
    if (!tooHigh.isEmpty())
        problems.append(tr("Above your limit of %1 m, points: %2").arg(QString::number(m_heightLimitM), listOf(tooHigh)));
    if (!outside.isEmpty())
        problems.append(tr("Outside the fence, points: %1").arg(listOf(outside)));
    if (!crossing.isEmpty())
        problems.append(tr("The route crosses the fence after points: %1").arg(listOf(crossing)));
    if (homeOutside)
        problems.append(tr("The takeoff place is outside the fence."));
    if (wayThereCrosses)
        problems.append(tr("The way to the first point crosses the fence."));
    if (wayBackCrosses)
        problems.append(tr("The way home crosses the fence."));
    if (m_problems == problems)
        return;
    m_problems = problems;
    emit problemsChanged();
}

void FlightPlan::retranslate()
{
    updateProblems();
}

void FlightPlan::load()
{
    const std::optional<QJsonObject> plan = readJsonFile(filePath());
    if (!plan) {
        setErrorText(tr("The saved plan could not be read."));
        return;
    }
    for (const QJsonValue item : (*plan)[QLatin1String("route")].toArray()) {
        const QGeoCoordinate coordinate = coordinateFrom(item[QLatin1String("place")]);
        const double heightM = item[QLatin1String("heightM")].toDouble(qQNaN());
        if (coordinate.isValid() && std::isfinite(heightM))
            m_route.append({.coordinate = coordinate, .heightM = validHeight(heightM)});
    }
    m_heightM = validHeight((*plan)[QLatin1String("heightM")].toDouble(m_heightM));
    m_speedMps = validSpeed((*plan)[QLatin1String("speedMps")].toDouble());
    m_returnsHome = (*plan)[QLatin1String("returnsHome")].toBool(true);
    setFence(pathFrom((*plan)[QLatin1String("fence")]));
    QList<PlanLineItem> lines;
    for (const QJsonValue item : (*plan)[QLatin1String("lines")].toArray()) {
        lines.append({.name = item[QLatin1String("name")].toString(),
                      .path = pathFrom(item[QLatin1String("path")]),
                      .closed = item[QLatin1String("closed")].toBool()});
    }
    addLines(lines);
}

void FlightPlan::save()
{
    QJsonArray route;
    for (const RoutePointItem &point : std::as_const(m_route)) {
        route.append(QJsonObject{{QStringLiteral("place"), jsonOf(point.coordinate)},
                                 {QStringLiteral("heightM"), point.heightM}});
    }
    QJsonArray lines;
    for (const PlanLineItem &line : std::as_const(m_lines)) {
        lines.append(QJsonObject{{QStringLiteral("name"), line.name},
                                 {QStringLiteral("path"), jsonOf(line.path)},
                                 {QStringLiteral("closed"), line.closed}});
    }
    const QString problem = writeJsonFile(filePath(), {
        {QStringLiteral("version"), 1},
        {QStringLiteral("route"), route},
        {QStringLiteral("heightM"), m_heightM},
        {QStringLiteral("speedMps"), m_speedMps},
        {QStringLiteral("returnsHome"), m_returnsHome},
        {QStringLiteral("fence"), jsonOf(m_fence)},
        {QStringLiteral("lines"), lines},
    });
    setErrorText(problem.isEmpty() ? QString() : tr("The plan could not be saved: %1").arg(problem));
}

void FlightPlan::setErrorText(const QString &text)
{
    if (m_errorText == text)
        return;
    m_errorText = text;
    emit errorTextChanged();
}
