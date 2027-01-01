// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_summary.h"
#include "models/chart_data.h"
#include "models/coverage_items.h"
#include "models/timeline_items.h"

#include <QGeoCoordinate>
#include <QList>
#include <QString>

// How well the outlined site was filmed. Left out of the report when there is no site.
struct CoverageReport {
    QList<QGeoCoordinate> site;
    CoverageImage image;
    double requiredCmPerPixel = 0;
    double detailedM2 = 0;
    double coarseM2 = 0;
    double missedM2 = 0;
    bool onlyWatched = false; // what nobody has looked at is missed too
    QList<GapItem> gaps;
    double withoutPositionS = 0;
    double withoutAngleS = 0;
    QString cameraText;
    bool groundKnown = false; // otherwise flat ground was assumed
};

struct FlightReport {
    QString title; // date and time of the flight
    QString logName;
    double durationS = 0;
    double skippedBytes = 0;
    groundseen::FlightSummary summary;
    QList<EventItem> events;
    QList<QGeoCoordinate> track;
    ChartData altitudeChart;
    QList<MarkerItem> markers;
    CoverageReport coverage;
};

// Writes the report as an A4 PDF. Returns an empty string or the reason of a failure.
// A file that already exists is replaced only when the new one is complete.
[[nodiscard]] QString writePdf(const FlightReport &report, const QString &path);
