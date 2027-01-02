// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QGeoCoordinate>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Results of the search for people, ready for QML. Times are seconds from the start of the flight.

// A place where there may be a person.
struct HintItem {
    Q_GADGET
    QML_VALUE_TYPE(hintItem)
    Q_PROPERTY(int number MEMBER number)
    Q_PROPERTY(double timeS MEMBER timeS)
    Q_PROPERTY(int pictureCount MEMBER pictureCount)
    Q_PROPERTY(int percent MEMBER percent)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(QString picture MEMBER picture)
    Q_PROPERTY(int verdict MEMBER verdict)

public:
    int number = -1; // stays the same while the search goes on
    double timeS = 0; // of the surest picture
    int pictureCount = 0;
    int percent = 0; // how sure the model is; this is not a probability
    QGeoCoordinate coordinate; // of the surest picture, invalid while the camera angle is unknown
    QGeoCoordinate firstCoordinate; // of the first picture that was searched, so it never moves
    QString picture; // a small cut-out as an address for an image item
    int verdict = 0; // HintSearch::Verdict

    bool operator==(const HintItem &) const = default;
};

// Hints that are close together. One that is alone is a group too.
struct HintGroupItem {
    Q_GADGET
    QML_VALUE_TYPE(hintGroupItem)
    Q_PROPERTY(int number MEMBER number)
    Q_PROPERTY(int count MEMBER count)
    Q_PROPERTY(int uncheckedCount MEMBER uncheckedCount)
    Q_PROPERTY(double timeS MEMBER timeS)
    Q_PROPERTY(HintItem best MEMBER best)

public:
    int number = -1; // stays the same while the search goes on
    int count = 0; // of the hints that are shown
    int uncheckedCount = 0;
    double timeS = 0; // when its first hint was seen
    HintItem best; // the surest one

    bool operator==(const HintGroupItem &) const = default;
};

// A sign on the map for one hint or for several that would lie on each other.
struct HintSignItem {
    Q_GADGET
    QML_VALUE_TYPE(hintSignItem)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(int count MEMBER count)
    Q_PROPERTY(int best MEMBER best)
    Q_PROPERTY(int percent MEMBER percent)
    Q_PROPERTY(double splitZoom MEMBER splitZoom)

public:
    QGeoCoordinate coordinate;
    int count = 0;
    int best = -1; // number of the surest hint
    int percent = 0;
    double splitZoom = 100; // from this zoom level on there are several signs

    bool operator==(const HintSignItem &) const = default;
};

// A frame around a finding in the picture that is on the screen.
struct HintMarkItem {
    Q_GADGET
    QML_VALUE_TYPE(hintMarkItem)
    Q_PROPERTY(QRectF box MEMBER box)
    Q_PROPERTY(int percent MEMBER percent)
    Q_PROPERTY(int verdict MEMBER verdict)

public:
    QRectF box; // each side of the picture is 1
    int percent = 0;
    int verdict = 0; // HintSearch::Verdict

    bool operator==(const HintMarkItem &) const = default;
};
