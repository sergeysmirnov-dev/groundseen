// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QGeoCoordinate>
#include <QImage>
#include <QList>
#include <QObject>
#include <QtQml/qqmlregistration.h>

// Results of the coverage check, ready for QML. Times are seconds from the start of the flight.

// Colored cells over the ground, north is up.
struct CoverageImage {
    Q_GADGET
    QML_VALUE_TYPE(coverageImage)
    Q_PROPERTY(QImage image MEMBER image)
    Q_PROPERTY(QGeoCoordinate northWest MEMBER northWest)
    Q_PROPERTY(double longitudeSpanDeg MEMBER longitudeSpanDeg)

public:
    QImage image;
    QGeoCoordinate northWest; // invalid when there is nothing to show
    double longitudeSpanDeg = 1;
};

// A part of the site that was not filmed with the required detail.
struct GapItem {
    Q_GADGET
    QML_VALUE_TYPE(gapItem)
    Q_PROPERTY(double areaM2 MEMBER areaM2)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)

public:
    double areaM2 = 0;
    QGeoCoordinate coordinate;
};

// A period when a place was in the frame.
struct MomentItem {
    Q_GADGET
    QML_VALUE_TYPE(momentItem)
    Q_PROPERTY(double startS MEMBER startS)
    Q_PROPERTY(double endS MEMBER endS)
    Q_PROPERTY(double bestS MEMBER bestS)
    Q_PROPERTY(double cmPerPixel MEMBER cmPerPixel)
    Q_PROPERTY(double angleDeg MEMBER angleDeg)
    Q_PROPERTY(bool detailed MEMBER detailed)

public:
    double startS = 0;
    double endS = 0;
    double bestS = 0; // the moment to look at; the numbers belong to it
    double cmPerPixel = 0;
    double angleDeg = 0; // 0 is straight from above
    bool detailed = false; // has the required detail

    bool operator==(const MomentItem &) const = default; // needed for a list property
};

// A place that the user clicked on the map.
struct PlaceItem {
    Q_GADGET
    QML_VALUE_TYPE(placeItem)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(QList<MomentItem> moments MEMBER moments)
    Q_PROPERTY(int directionCount MEMBER directionCount)

public:
    QGeoCoordinate coordinate; // invalid when no place is selected
    QList<MomentItem> moments; // the finest detail first
    int directionCount = 0;    // of 9, counts only frames with the required detail
};
