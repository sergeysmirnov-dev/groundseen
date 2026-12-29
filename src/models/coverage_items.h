// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QGeoCoordinate>
#include <QImage>
#include <QList>
#include <QObject>
#include <QtQml/qqmlregistration.h>

// Results of the coverage check, ready for QML. Times are seconds from the start of the flight.

// The same on the map, in the panel and in the report.
struct CoverageColors {
    static constexpr QColor detailed{0x1b, 0xaf, 0x7a};
    static constexpr QColor coarse{0x8b, 0x6f, 0xe0};
    static constexpr QColor missed{0xe8, 0x59, 0x0c};
};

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
    Q_PROPERTY(QString flightName MEMBER flightName)
    Q_PROPERTY(bool onVideo MEMBER onVideo)
    Q_PROPERTY(double videoS MEMBER videoS)

public:
    double startS = 0;
    double endS = 0;
    double bestS = 0; // the moment to look at; the numbers belong to it
    double cmPerPixel = 0;
    double angleDeg = 0; // 0 is straight from above
    bool detailed = false; // has the required detail
    QString flightName; // empty for the open one; the times belong to this flight
    // The place is on a video of the open flight, and this is the moment to look at there.
    bool onVideo = false;
    double videoS = 0;

    bool operator==(const MomentItem &) const = default; // needed for a list property
};

// A place that the user marked, with a moment of the flight that shows it.
struct MarkerItem {
    Q_GADGET
    QML_VALUE_TYPE(markerItem)
    Q_PROPERTY(double timeS MEMBER timeS)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString note MEMBER note)
    Q_PROPERTY(int kind MEMBER kind)

public:
    double timeS = 0;
    QGeoCoordinate coordinate;
    QString name;
    QString note;
    int kind = 0; // FlightNotes::MarkerKind
};

// A place that the user clicked on the map.
struct PlaceItem {
    Q_GADGET
    QML_VALUE_TYPE(placeItem)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(QList<MomentItem> moments MEMBER moments)
    Q_PROPERTY(int directionCount MEMBER directionCount)
    Q_PROPERTY(bool onlyPhotos MEMBER onlyPhotos)

public:
    QGeoCoordinate coordinate; // invalid when no place is selected
    QList<MomentItem> moments; // the finest detail first
    int directionCount = 0;    // of 9, counts only frames with the required detail
    bool onlyPhotos = false;   // every moment is a photo
};
