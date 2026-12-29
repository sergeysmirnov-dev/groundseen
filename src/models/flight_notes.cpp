// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_notes.h"

#include "models/json_file.h"

#include <QMetaEnum>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace {

template <typename Enum>
Enum enumFrom(const QJsonValue &name, Enum otherwise)
{
    bool known = false;
    const int value = QMetaEnum::fromType<Enum>().keyToValue(name.toString().toLatin1().constData(), &known);
    return known ? Enum(value) : otherwise;
}

template <typename Enum>
QString nameOf(Enum value)
{
    return QString::fromLatin1(QMetaEnum::fromType<Enum>().valueToKey(value));
}

} // namespace

FlightNotes::FlightNotes(QObject *parent) : QObject(parent) {}

void FlightNotes::setFlight(FlightReplay *flight)
{
    if (m_flight == flight)
        return;
    if (m_flight)
        m_flight->disconnect(this);
    m_flight = flight;
    if (m_flight)
        connect(m_flight, &FlightReplay::flightIdChanged, this, &FlightNotes::followFlight);
    emit flightChanged();
    load();
}

void FlightNotes::setSite(const QList<QGeoCoordinate> &corners)
{
    // Less than three corners have no area.
    const QList<QGeoCoordinate> site = corners.size() < 3 ? QList<QGeoCoordinate>() : corners;
    if (m_site == site)
        return;
    m_site = site;
    emit siteChanged();
    save();
}

void FlightNotes::setCameraDirection(CameraDirection direction)
{
    if (m_cameraDirection == direction)
        return;
    m_cameraDirection = direction;
    emit cameraDirectionChanged();
    save();
}

void FlightNotes::setFilming(Filming filming)
{
    if (m_filming == filming)
        return;
    m_filming = filming;
    emit filmingChanged();
    save();
}

void FlightNotes::addMarker(const QGeoCoordinate &coordinate, double timeS, const QString &name,
                            const QString &note)
{
    addMarkers({{.timeS = timeS, .coordinate = coordinate, .name = name, .note = note}});
}

void FlightNotes::addMarkers(const QList<MarkerItem> &markers)
{
    const qsizetype countBefore = m_markers.size();
    for (const MarkerItem &marker : markers) {
        if (!marker.coordinate.isValid() || !std::isfinite(marker.timeS))
            continue;
        const auto next = std::ranges::upper_bound(m_markers, marker.timeS, {}, &MarkerItem::timeS);
        m_markers.insert(next, {.timeS = marker.timeS,
                                .coordinate = marker.coordinate,
                                .name = marker.name.trimmed(),
                                .note = marker.note.trimmed()});
    }
    if (m_markers.size() == countBefore)
        return;
    emit markersChanged();
    save();
}

void FlightNotes::changeMarker(int index, const QString &name, const QString &note)
{
    if (index < 0 || index >= m_markers.size())
        return;
    m_markers[index].name = name.trimmed();
    m_markers[index].note = note.trimmed();
    emit markersChanged();
    save();
}

void FlightNotes::removeMarker(int index)
{
    if (index < 0 || index >= m_markers.size())
        return;
    m_markers.removeAt(index);
    emit markersChanged();
    save();
}

QString FlightNotes::filePath() const
{
    const QString id = m_flight ? m_flight->flightId() : QString();
    if (id.isEmpty())
        return {};
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return folder + QStringLiteral("/flights/") + id + QStringLiteral(".json");
}

void FlightNotes::followFlight()
{
    // The first notes of a live flight may be older than the id of its recording.
    const bool hasNotes = !m_site.isEmpty() || m_cameraDirection != NotConfirmed || m_filming != NotChosen
        || !m_markers.isEmpty();
    if (m_flight->isLive() && !m_flight->flightId().isEmpty() && hasNotes)
        save();
    else
        load();
}

void FlightNotes::load()
{
    m_site.clear();
    m_cameraDirection = NotConfirmed;
    m_filming = NotChosen;
    m_markers.clear();
    setErrorText({});

    const std::optional<QJsonObject> saved = readJsonFile(filePath());
    if (!saved)
        setErrorText(tr("The notes for this flight could not be read."));
    if (saved && !saved->isEmpty()) {
        const QJsonObject &notes = *saved;
        m_site = pathFrom(notes[QLatin1String("site")]);
        if (m_site.size() < 3)
            m_site.clear();
        m_cameraDirection = enumFrom(notes[QLatin1String("cameraDirection")], NotConfirmed);
        m_filming = enumFrom(notes[QLatin1String("filming")], NotChosen);

        for (const QJsonValue marker : notes[QLatin1String("markers")].toArray()) {
            const QGeoCoordinate coordinate = coordinateFrom(marker[QLatin1String("place")]);
            const double timeS = marker[QLatin1String("timeS")].toDouble(qQNaN());
            if (coordinate.isValid() && std::isfinite(timeS)) {
                m_markers.append({.timeS = timeS,
                                  .coordinate = coordinate,
                                  .name = marker[QLatin1String("name")].toString(),
                                  .note = marker[QLatin1String("note")].toString()});
            }
        }
        std::ranges::stable_sort(m_markers, {}, &MarkerItem::timeS);
    }
    emit siteChanged();
    emit cameraDirectionChanged();
    emit filmingChanged();
    emit markersChanged();
    emit reloaded();
}

void FlightNotes::save()
{
    const QString path = filePath();
    if (path.isEmpty())
        return;

    QJsonArray markers;
    for (const MarkerItem &marker : std::as_const(m_markers)) {
        markers.append(QJsonObject{{QStringLiteral("timeS"), marker.timeS},
                                   {QStringLiteral("place"), jsonOf(marker.coordinate)},
                                   {QStringLiteral("name"), marker.name},
                                   {QStringLiteral("note"), marker.note}});
    }
    const QJsonObject notes{
        {QStringLiteral("version"), 1},
        {QStringLiteral("site"), jsonOf(m_site)},
        {QStringLiteral("cameraDirection"), nameOf(m_cameraDirection)},
        {QStringLiteral("filming"), nameOf(m_filming)},
        {QStringLiteral("markers"), markers},
    };

    const QString problem = writeJsonFile(path, notes);
    setErrorText(problem.isEmpty() ? QString() : tr("The notes could not be saved: %1").arg(problem));
}

void FlightNotes::setErrorText(const QString &text)
{
    if (m_errorText == text)
        return;
    m_errorText = text;
    emit errorTextChanged();
}
