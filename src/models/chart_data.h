// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QtQml/qqmlregistration.h>

#include <cmath>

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

    // From the end of the curve to the newest value of a live flight. The curve itself is made anew only
    // once a second. Empty when there is no value, or when the curve ended long ago.
    Q_INVOKABLE QList<QPointF> tipIn(QPointF newest, double durationS, double width, double height) const
    {
        constexpr double longestS = 2;
        if (durationS <= 0 || std::isnan(newest.y()) || segments.isEmpty() || segments.last().isEmpty())
            return {};
        const QPointF last = segments.last().last();
        if (newest.x() <= last.x() || newest.x() - last.x() > longestS)
            return {};
        const ChartData tip{.segments = {{last, newest}}, .minimum = minimum, .maximum = maximum};
        return tip.pathsIn(durationS, width, height).first();
    }
};
