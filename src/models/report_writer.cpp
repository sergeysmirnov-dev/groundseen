// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/report_writer.h"

#include "core/flight_summary.h"
#include "models/flight_report.h"

ReportWriter::ReportWriter(QObject *parent) : QObject(parent) {}

const FlightReplay *ReportWriter::flight() const
{
    return m_coverage && m_coverage->notes() ? m_coverage->notes()->flight() : nullptr;
}

QString ReportWriter::suggestedName() const
{
    return flight() ? flight()->startTime().toString(QStringLiteral("'flight_'yyyy-MM-dd_HHmm'.pdf'")) : QString();
}

QString ReportWriter::save(const QUrl &file) const
{
    if (!flight() || !flight()->vehicle())
        return tr("No flight is open.");
    const FlightReplay &replay = *flight();
    const FlightNotes &notes = *m_coverage->notes();

    CoverageReport coverage;
    if (!notes.site().isEmpty() && m_coverage->isBusy())
        return tr("The coverage is still being calculated.");
    if (!notes.site().isEmpty() && m_coverage->isAvailable()) {
        coverage = {.site = notes.site(),
                    .image = m_coverage->coverage(),
                    .requiredCmPerPixel = m_coverage->requiredCmPerPixel(),
                    .detailedM2 = m_coverage->detailedM2(),
                    .coarseM2 = m_coverage->coarseM2(),
                    .missedM2 = m_coverage->missedM2(),
                    .onlyWatched = m_coverage->filming() == FlightNotes::OnlyWatched,
                    .gaps = m_coverage->gaps(),
                    .withoutPositionS = m_coverage->withoutPositionS(),
                    .withoutAngleS = m_coverage->withoutAngleS(),
                    .cameraText = m_coverage->cameraText(),
                    .groundKnown = m_coverage->isGroundKnown()};
    }
    return writePdf({.title = replay.title(),
                     .logName = replay.logName(),
                     .durationS = replay.durationS(),
                     .skippedBytes = replay.skippedBytes(),
                     .summary = groundseen::summaryOf(*replay.vehicle()),
                     .events = replay.events(),
                     .track = replay.track(),
                     .altitudeChart = replay.altitudeChart(),
                     .markers = notes.markers(),
                     .coverage = coverage},
                    file.toLocalFile());
}
