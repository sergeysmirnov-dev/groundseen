// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QtQml/qqmlregistration.h>

// One curve, ready to draw: x is seconds from the start of the flight.
// It is split into segments where the link was lost, so that no line covers the gap.
struct ChartData {
    Q_GADGET
    QML_VALUE_TYPE(chartData)
    Q_PROPERTY(QList<QList<QPointF>> segments MEMBER segments)
    Q_PROPERTY(double minimum MEMBER minimum)
    Q_PROPERTY(double maximum MEMBER maximum)

public:
    QList<QList<QPointF>> segments;
    double minimum = 0;
    double maximum = 1;

    // The curve in pixels, with the whole flight across the full width. Counted here because
    // a script in QML is too slow to do it every second of a live flight.
    Q_INVOKABLE QList<QList<QPointF>> pathsIn(double durationS, double width, double height) const
    {
        if (durationS <= 0)
            return {};
        QList<QList<QPointF>> paths = segments;
        for (QList<QPointF> &path : paths) {
            for (QPointF &point : path) {
                point = {point.x() / durationS * width,
                         (maximum - point.y()) / (maximum - minimum) * height};
            }
        }
        return paths;
    }
};
