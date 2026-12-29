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
    Q_PROPERTY(double timeS MEMBER timeS)
    Q_PROPERTY(int pictureCount MEMBER pictureCount)
    Q_PROPERTY(int percent MEMBER percent)
    Q_PROPERTY(QGeoCoordinate coordinate MEMBER coordinate)
    Q_PROPERTY(QString picture MEMBER picture)
    Q_PROPERTY(int verdict MEMBER verdict)

public:
    double timeS = 0; // of the surest picture
    int pictureCount = 0;
    int percent = 0; // how sure the model is; this is not a probability
    QGeoCoordinate coordinate; // invalid while the camera angle is unknown
    QString picture; // a small cut-out as an address for an image item
    int verdict = 0; // HintSearch::Verdict

    bool operator==(const HintItem &) const = default;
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
