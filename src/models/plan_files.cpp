// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/plan_files.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

using namespace groundseen;

namespace {

constexpr qint64 kMaxFileBytes = 10'000'000;

const QString kRoute = QStringLiteral("route");
const QString kFence = QStringLiteral("fence");
const QString kSite = QStringLiteral("site");

bool isKml(const QString &path)
{
    return QFileInfo(path).suffix().compare(QLatin1String("kml"), Qt::CaseInsensitive) == 0;
}

} // namespace

PlanFiles::PlanFiles(QObject *parent) : QObject(parent) {}

bool PlanFiles::hasFlight() const
{
    return m_notes && m_notes->flight() && m_notes->flight()->isLoaded();
}

QList<GeoShape> PlanFiles::shapes() const
{
    QList<GeoShape> shapes;
    const QList<RoutePointItem> route = m_plan->route();
    if (route.size() > 1) {
        GeoShape shape{.type = GeoShape::Line, .name = tr("Route"), .role = kRoute};
        for (const RoutePointItem &point : route) {
            QGeoCoordinate coordinate = point.coordinate;
            coordinate.setAltitude(point.heightM);
            shape.path.append(coordinate);
        }
        shape.note = tr("Heights are counted from the takeoff point.");
        shapes.append(shape);
    }
    if (!m_plan->fence().isEmpty())
        shapes.append({.type = GeoShape::Area, .name = tr("Fence"), .role = kFence, .path = m_plan->fence()});
    for (const PlanLineItem &line : m_plan->lines())
        shapes.append({.type = line.closed ? GeoShape::Area : GeoShape::Line, .name = line.name, .path = line.path});
    if (hasFlight()) {
        if (!m_notes->site().isEmpty())
            shapes.append({.type = GeoShape::Area, .name = tr("Survey area"), .role = kSite, .path = m_notes->site()});
        for (const MarkerItem &marker : m_notes->markers())
            shapes.append({.type = GeoShape::Point, .name = marker.name, .note = marker.note, .path = {marker.coordinate}});
    }
    return shapes;
}

QString PlanFiles::save(const QUrl &file) const
{
    const QString path = file.toLocalFile();
    const QList<GeoShape> content = shapes();
    if (content.isEmpty())
        return tr("There is nothing to save yet.");
    const QByteArray bytes = isKml(path) ? toKml(content) : toGeoJson(content);
    QSaveFile target(path);
    if (!target.open(QIODevice::WriteOnly) || target.write(bytes) != bytes.size() || !target.commit())
        return tr("The file could not be saved: %1").arg(target.errorString());
    return tr("Saved: %n shape(s).", "", int(content.size()));
}

QString PlanFiles::open(const QUrl &file)
{
    QFile source(file.toLocalFile());
    if (!source.open(QIODevice::ReadOnly))
        return tr("The file could not be opened: %1").arg(source.errorString());
    if (source.size() > kMaxFileBytes)
        return tr("The file is too large: only files up to 10 MB are supported.");
    const QByteArray bytes = source.readAll();
    const auto content = isKml(source.fileName()) ? fromKml(bytes) : fromGeoJson(bytes);
    if (!content)
        return tr("This is not a GeoJSON or KML file.");

    int withoutFlightCount = 0;
    QList<QGeoCoordinate> path;
    QList<PlanLineItem> lines;
    QList<MarkerItem> markers;
    int addedCount = 0;
    for (const GeoShape &shape : *content) {
        if (shape.type == GeoShape::Point && !hasFlight()) {
            ++withoutFlightCount;
            continue;
        }
        if (shape.type == GeoShape::Point) {
            markers.append({.timeS = m_notes->flight()->positionS(),
                            .coordinate = shape.path.first(),
                            .name = shape.name,
                            .note = shape.note});
        } else if (shape.role == kRoute && m_plan->route().isEmpty()) {
            Route route = m_plan->plannedRoute();
            for (const QGeoCoordinate &point : shape.path) {
                const bool hasHeight = point.type() == QGeoCoordinate::Coordinate3D;
                route.points.push_back({.place = {point.latitude(), point.longitude()},
                                        .heightM = hasHeight ? point.altitude() : m_plan->heightM()});
            }
            m_plan->setPlannedRoute(route);
        } else if (shape.role == kFence && m_plan->fence().isEmpty()) {
            m_plan->setFence(shape.path);
        } else if (shape.role == kSite && hasFlight() && m_notes->site().isEmpty()) {
            m_notes->setSite(shape.path);
        } else {
            lines.append({.name = shape.name, .path = shape.path, .closed = shape.type == GeoShape::Area});
        }
        path.append(shape.path);
        ++addedCount;
    }
    m_plan->addLines(lines);
    if (!markers.isEmpty())
        m_notes->addMarkers(markers);
    if (!path.isEmpty())
        emit opened(path);
    QString text = tr("Added: %n shape(s).", "", addedCount);
    if (withoutFlightCount > 0) {
        text += QLatin1Char(' ')
            + tr("Not added: %n place(s). Markers belong to a flight, so open a log first.", "", withoutFlightCount);
    }
    return text;
}
