// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/geo_file.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <cmath>

namespace {

// Adds a shape unless too few of its coordinates make sense.
void addShape(QList<GeoShape> &shapes, GeoShape shape)
{
    shape.path.removeIf([](const QGeoCoordinate &coordinate) { return !coordinate.isValid(); });
    if (shape.type == GeoShape::Area && shape.path.size() > 1 && shape.path.first() == shape.path.last())
        shape.path.removeLast();
    const qsizetype minimum = shape.type == GeoShape::Point ? 1 : shape.type == GeoShape::Line ? 2 : 3;
    if (shape.path.size() >= minimum)
        shapes.append(shape);
}

QGeoCoordinate coordinateOf(double latitude, double longitude, double altitude)
{
    QGeoCoordinate coordinate(latitude, longitude);
    if (std::isfinite(altitude))
        coordinate.setAltitude(altitude);
    return coordinate;
}

// GeoJSON

// Both formats put the longitude first.
QJsonArray positionOf(const QGeoCoordinate &coordinate)
{
    QJsonArray position{coordinate.longitude(), coordinate.latitude()};
    if (std::isfinite(coordinate.altitude()))
        position.append(coordinate.altitude());
    return position;
}

QGeoCoordinate coordinateFromPosition(const QJsonValue &position)
{
    return coordinateOf(position[1].toDouble(qQNaN()), position[0].toDouble(qQNaN()),
                        position[2].toDouble(qQNaN()));
}

QList<QGeoCoordinate> pathFromPositions(const QJsonValue &positions)
{
    QList<QGeoCoordinate> path;
    for (const QJsonValue position : positions.toArray())
        path.append(coordinateFromPosition(position));
    return path;
}

void readGeometry(const QJsonValue &geometry, const GeoShape &description, QList<GeoShape> &shapes)
{
    const QString type = geometry[QLatin1String("type")].toString();
    const QJsonValue coordinates = geometry[QLatin1String("coordinates")];
    const auto add = [&](GeoShape::Type shapeType, const QList<QGeoCoordinate> &path) {
        GeoShape shape = description;
        shape.type = shapeType;
        shape.path = path;
        addShape(shapes, shape);
    };
    if (type == QLatin1String("Point")) {
        add(GeoShape::Point, {coordinateFromPosition(coordinates)});
    } else if (type == QLatin1String("LineString")) {
        add(GeoShape::Line, pathFromPositions(coordinates));
    } else if (type == QLatin1String("Polygon")) {
        add(GeoShape::Area, pathFromPositions(coordinates[0]));
    } else if (type == QLatin1String("MultiPoint")) {
        for (const QJsonValue position : coordinates.toArray())
            add(GeoShape::Point, {coordinateFromPosition(position)});
    } else if (type == QLatin1String("MultiLineString")) {
        for (const QJsonValue line : coordinates.toArray())
            add(GeoShape::Line, pathFromPositions(line));
    } else if (type == QLatin1String("MultiPolygon")) {
        for (const QJsonValue area : coordinates.toArray())
            add(GeoShape::Area, pathFromPositions(area[0]));
    } else if (type == QLatin1String("GeometryCollection")) {
        for (const QJsonValue part : geometry[QLatin1String("geometries")].toArray())
            readGeometry(part, description, shapes);
    }
}

// KML

QString kmlCoordinates(const GeoShape &shape)
{
    QStringList positions;
    const auto add = [&positions](const QGeoCoordinate &coordinate) {
        QString position = QString::number(coordinate.longitude(), 'f', 8) + QLatin1Char(',')
            + QString::number(coordinate.latitude(), 'f', 8);
        if (std::isfinite(coordinate.altitude()))
            position += QLatin1Char(',') + QString::number(coordinate.altitude(), 'f', 2);
        positions.append(position);
    };
    for (const QGeoCoordinate &coordinate : shape.path)
        add(coordinate);
    if (shape.type == GeoShape::Area)
        add(shape.path.first());
    return positions.join(QLatin1Char(' '));
}

QList<QGeoCoordinate> pathFromKml(const QString &text)
{
    QList<QGeoCoordinate> path;
    for (const QString &position : text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)) {
        const QStringList parts = position.split(QLatin1Char(','));
        bool latitudeOk = false;
        bool longitudeOk = false;
        const double longitude = parts.value(0).toDouble(&longitudeOk);
        const double latitude = parts.value(1).toDouble(&latitudeOk);
        bool altitudeOk = false;
        const double altitude = parts.value(2).toDouble(&altitudeOk);
        path.append(latitudeOk && longitudeOk
                        ? coordinateOf(latitude, longitude, altitudeOk ? altitude : qQNaN())
                        : QGeoCoordinate());
    }
    return path;
}

QList<GeoShape> readPlacemark(QXmlStreamReader &xml)
{
    GeoShape description;
    QList<GeoShape> parts;
    GeoShape::Type type = GeoShape::Point;
    bool inHole = false;
    while (!xml.atEnd()) {
        xml.readNext();
        const QStringView tag = xml.name();
        if (xml.isEndElement()) {
            if (tag == QLatin1String("Placemark"))
                break;
            if (tag == QLatin1String("innerBoundaryIs"))
                inHole = false;
        }
        if (!xml.isStartElement())
            continue;
        if (tag == QLatin1String("name")) {
            description.name = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
        } else if (tag == QLatin1String("description")) {
            description.note = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
        } else if (tag == QLatin1String("Data") && xml.attributes().value(QLatin1String("name")) == QLatin1String("role")) {
            description.role = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else if (tag == QLatin1String("Point")) {
            type = GeoShape::Point;
        } else if (tag == QLatin1String("LineString")) {
            type = GeoShape::Line;
        } else if (tag == QLatin1String("Polygon")) {
            type = GeoShape::Area;
        } else if (tag == QLatin1String("innerBoundaryIs")) {
            inHole = true;
        } else if (tag == QLatin1String("coordinates") && !inHole) {
            parts.append({.type = type, .path = pathFromKml(xml.readElementText())});
        }
    }
    // The name may come after the coordinates.
    QList<GeoShape> shapes;
    for (const GeoShape &part : std::as_const(parts)) {
        GeoShape shape = description;
        shape.type = part.type;
        shape.path = part.path;
        addShape(shapes, shape);
    }
    return shapes;
}

} // namespace

QByteArray toGeoJson(const QList<GeoShape> &shapes)
{
    QJsonArray features;
    for (const GeoShape &shape : shapes) {
        QJsonArray positions;
        for (const QGeoCoordinate &coordinate : shape.path)
            positions.append(positionOf(coordinate));
        QJsonObject geometry;
        switch (shape.type) {
        case GeoShape::Point:
            geometry = {{QStringLiteral("type"), QStringLiteral("Point")},
                        {QStringLiteral("coordinates"), positions.first()}};
            break;
        case GeoShape::Line:
            geometry = {{QStringLiteral("type"), QStringLiteral("LineString")},
                        {QStringLiteral("coordinates"), positions}};
            break;
        case GeoShape::Area: {
            positions.append(positions.first());
            QJsonArray borders; // the holes would follow the outer one
            borders.append(positions);
            geometry = {{QStringLiteral("type"), QStringLiteral("Polygon")},
                        {QStringLiteral("coordinates"), borders}};
            break;
        }
        }
        QJsonObject properties{{QStringLiteral("name"), shape.name}};
        if (!shape.note.isEmpty())
            properties[QLatin1String("description")] = shape.note;
        if (!shape.role.isEmpty())
            properties[QLatin1String("role")] = shape.role;
        features.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("Feature")},
                                    {QStringLiteral("properties"), properties},
                                    {QStringLiteral("geometry"), geometry}});
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("type"), QStringLiteral("FeatureCollection")},
                                     {QStringLiteral("features"), features}})
        .toJson();
}

std::optional<QList<GeoShape>> fromGeoJson(const QByteArray &content)
{
    const QJsonObject root = QJsonDocument::fromJson(content).object();
    if (!root.contains(QLatin1String("type")))
        return std::nullopt;
    QJsonArray features;
    if (root[QLatin1String("type")] == QLatin1String("FeatureCollection"))
        features = root[QLatin1String("features")].toArray();
    else if (root[QLatin1String("type")] == QLatin1String("Feature"))
        features = {root};
    else
        features = {QJsonObject{{QStringLiteral("geometry"), root}}};

    QList<GeoShape> shapes;
    for (const QJsonValue feature : std::as_const(features)) {
        const QJsonValue properties = feature[QLatin1String("properties")];
        const GeoShape description{.name = properties[QLatin1String("name")].toString(),
                                   .note = properties[QLatin1String("description")].toString(),
                                   .role = properties[QLatin1String("role")].toString()};
        readGeometry(feature[QLatin1String("geometry")], description, shapes);
    }
    return shapes;
}

QByteArray toKml(const QList<GeoShape> &shapes)
{
    QByteArray content;
    QXmlStreamWriter xml(&content);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement(QStringLiteral("kml"));
    xml.writeDefaultNamespace(QStringLiteral("http://www.opengis.net/kml/2.2"));
    xml.writeStartElement(QStringLiteral("Document"));
    for (const GeoShape &shape : shapes) {
        xml.writeStartElement(QStringLiteral("Placemark"));
        xml.writeTextElement(QStringLiteral("name"), shape.name);
        if (!shape.note.isEmpty())
            xml.writeTextElement(QStringLiteral("description"), shape.note);
        if (!shape.role.isEmpty()) {
            xml.writeStartElement(QStringLiteral("ExtendedData"));
            xml.writeStartElement(QStringLiteral("Data"));
            xml.writeAttribute(QStringLiteral("name"), QStringLiteral("role"));
            xml.writeTextElement(QStringLiteral("value"), shape.role);
            xml.writeEndElement();
            xml.writeEndElement();
        }
        switch (shape.type) {
        case GeoShape::Point:
            xml.writeStartElement(QStringLiteral("Point"));
            break;
        case GeoShape::Line:
            xml.writeStartElement(QStringLiteral("LineString"));
            break;
        case GeoShape::Area:
            xml.writeStartElement(QStringLiteral("Polygon"));
            break;
        }
        if (std::isfinite(shape.path.first().altitude()))
            xml.writeTextElement(QStringLiteral("altitudeMode"), QStringLiteral("relativeToGround"));
        if (shape.type == GeoShape::Area) {
            xml.writeStartElement(QStringLiteral("outerBoundaryIs"));
            xml.writeStartElement(QStringLiteral("LinearRing"));
        }
        xml.writeTextElement(QStringLiteral("coordinates"), kmlCoordinates(shape));
        if (shape.type == GeoShape::Area) {
            xml.writeEndElement();
            xml.writeEndElement();
        }
        xml.writeEndElement();
        xml.writeEndElement();
    }
    xml.writeEndDocument();
    return content;
}

std::optional<QList<GeoShape>> fromKml(const QByteArray &content)
{
    QXmlStreamReader xml(content);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("kml"))
        return std::nullopt;
    QList<GeoShape> shapes;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == QLatin1String("Placemark"))
            shapes.append(readPlacemark(xml));
    }
    // What was read before a broken place is still useful.
    if (xml.hasError() && shapes.isEmpty())
        return std::nullopt;
    return shapes;
}
