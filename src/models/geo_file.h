// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QGeoCoordinate>
#include <QList>
#include <QString>

#include <optional>

// Shapes on a map as other programs exchange them, in the GeoJSON and KML formats.
struct GeoShape {
    enum Type { Point, Line, Area };

    Type type = Point;
    QString name;
    QString note;
    // What the shape means for this program, for example "route". Other programs keep it as
    // an unknown property or lose it.
    QString role;
    QList<QGeoCoordinate> path; // one coordinate for a point, no repeated corner for an area

    bool operator==(const GeoShape &) const = default;
};

[[nodiscard]] QByteArray toGeoJson(const QList<GeoShape> &shapes);
[[nodiscard]] QByteArray toKml(const QList<GeoShape> &shapes);

// Empty when the content is not of this format at all. Shapes with broken coordinates are
// left out, holes of areas too.
[[nodiscard]] std::optional<QList<GeoShape>> fromGeoJson(const QByteArray &content);
[[nodiscard]] std::optional<QList<GeoShape>> fromKml(const QByteArray &content);
