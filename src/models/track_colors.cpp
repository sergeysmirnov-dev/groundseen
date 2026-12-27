// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/track_colors.h"

#include "analysis/track_coloring.h"
#include "core/flight_summary.h"
#include "models/number_text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace groundseen;

namespace {

// From low to high, readable over the dark edge of the track.
constexpr std::array<QColor, 5> kStepColors = {
    QColor(0x17, 0x57, 0xac), QColor(0x23, 0x70, 0xcd), QColor(0x33, 0x8c, 0xed),
    QColor(0x6a, 0xab, 0xf1), QColor(0xb6, 0xd5, 0xf8),
};
constexpr double kMinStepM = 1;
constexpr QColor kUnknownColor(0x8c, 0x8c, 0x8c);
constexpr QColor kOneColor(0x17, 0x69, 0xc4);

// Few steps still use the whole range of colors.
QColor colorOf(int step, int stepCount)
{
    if (step < 0)
        return kUnknownColor;
    if (stepCount < 2)
        return kStepColors[kStepColors.size() / 2];
    return kStepColors[std::size_t(step) * (kStepColors.size() - 1) / std::size_t(stepCount - 1)];
}

TrackValue valueOf(TrackColors::ColorBy colorBy)
{
    switch (colorBy) {
    case TrackColors::Speed:
        return TrackValue::Speed;
    case TrackColors::GpsAccuracy:
        return TrackValue::GpsError;
    default:
        return TrackValue::Altitude;
    }
}

} // namespace

TrackColors::TrackColors(QObject *parent) : QObject(parent) {}

void TrackColors::setFlight(FlightReplay *flight)
{
    if (m_flight == flight)
        return;
    if (m_flight)
        m_flight->disconnect(this);
    m_flight = flight;
    if (m_flight) {
        connect(m_flight, &FlightReplay::flightChanged, this, &TrackColors::update);
        connect(m_flight, &FlightReplay::liveChanged, this, &TrackColors::update);
        connect(m_flight, &FlightReplay::dataChanged, this, &TrackColors::followData);
    }
    emit flightChanged();
    update();
}

void TrackColors::setColorBy(ColorBy colorBy)
{
    if (m_colorBy == colorBy)
        return;
    m_colorBy = colorBy;
    emit colorByChanged();
    update();
}

void TrackColors::addPiece(std::span<const PositionSample> positions, const QColor &color)
{
    constexpr qsizetype kMaxPoints = 500;
    std::vector<PositionSample> points = simplifiedTrack(positions, kMinStepM);
    points.push_back(positions.back()); // the next piece starts here

    QList<QGeoCoordinate> path;
    for (const PositionSample &point : points) {
        path.append(QGeoCoordinate(point.latitudeDeg, point.longitudeDeg));
        if (path.size() == kMaxPoints) {
            m_pieces.append({.path = path, .color = color});
            path = {path.last()};
        }
    }
    if (path.size() > 1)
        m_pieces.append({.path = path, .color = color});
}

void TrackColors::followData()
{
    constexpr std::int64_t kTailUs = 30'000'000;
    const VehicleData *vehicle = m_flight->vehicle();
    if (!m_flight->isLive() || !vehicle)
        return;
    const std::span<const PositionSample> positions = vehicle->positions.samples();
    if (positions.size() <= m_drawnCount)
        return;
    // The tail starts with the last point that is already drawn.
    const std::size_t first = m_drawnCount > 0 ? m_drawnCount - 1 : 0;
    if (positions.back().timestampUs - positions[first].timestampUs > kTailUs) {
        update();
        return;
    }
    m_tail.path.clear();
    for (const PositionSample &position : simplifiedTrack(positions.subspan(first), kMinStepM))
        m_tail.path.append(QGeoCoordinate(position.latitudeDeg, position.longitudeDeg));
    m_tail.color = m_colorBy == OneColor ? kOneColor : m_pieces.isEmpty() ? kUnknownColor : m_pieces.last().color;
    emit tailChanged();
}

void TrackColors::update()
{
    m_pieces.clear();
    m_legend.clear();
    const VehicleData *vehicle = m_flight ? m_flight->vehicle() : nullptr;
    if (vehicle && m_colorBy == OneColor && !vehicle->positions.samples().empty()) {
        addPiece(vehicle->positions.samples(), kOneColor);
    } else if (vehicle && m_colorBy != OneColor) {
        const TrackColoring coloring = trackColoringOf(*vehicle, valueOf(m_colorBy));
        const std::span<const PositionSample> positions = vehicle->positions.samples();
        const int stepCount = std::max(int(coloring.bounds.size()) - 1, 0);
        for (const TrackPiece &piece : coloring.pieces) {
            addPiece(positions.subspan(piece.firstPoint, piece.lastPoint - piece.firstPoint + 1),
                     colorOf(piece.step, stepCount));
        }

        const QString unit = m_colorBy == Speed ? tr("m/s") : tr("m");
        for (int step = 0; step < stepCount; ++step) {
            const double from = coloring.bounds[std::size_t(step)];
            const double to = coloring.bounds[std::size_t(step) + 1];
            const QString text = std::isinf(to) ? tr("over %1 %2").arg(numberText(from)).arg(unit)
                                                : tr("%1 to %2 %3").arg(numberText(from), numberText(to), unit);
            m_legend.append({.text = text, .color = colorOf(step, stepCount)});
        }
        if (std::ranges::any_of(coloring.pieces, [](const TrackPiece &piece) { return piece.step < 0; }))
            m_legend.append({.text = tr("no data"), .color = kUnknownColor});
    }
    m_drawnCount = vehicle ? vehicle->positions.samples().size() : 0;
    m_tail = {};
    emit piecesChanged();
    emit tailChanged();
}
