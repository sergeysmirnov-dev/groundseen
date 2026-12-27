// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_notes.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaEnum>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace {

QJsonArray toJson(const QGeoCoordinate &coordinate)
{
    return {coordinate.latitude(), coordinate.longitude()};
}

// Returns an invalid coordinate when the value is broken.
QGeoCoordinate coordinateFrom(const QJsonValue &value)
{
    return QGeoCoordinate(value[0].toDouble(qQNaN()), value[1].toDouble(qQNaN()));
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

void FlightNotes::addMarker(const QGeoCoordinate &coordinate, double timeS, const QString &name,
                            const QString &note)
{
    if (!coordinate.isValid() || !std::isfinite(timeS))
        return;
    const auto next = std::ranges::upper_bound(m_markers, timeS, {}, &MarkerItem::timeS);
    m_markers.insert(next, {.timeS = timeS,
                            .coordinate = coordinate,
                            .name = name.trimmed(),
                            .note = note.trimmed()});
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
    const bool hasNotes = !m_site.isEmpty() || m_cameraDirection != NotConfirmed || !m_markers.isEmpty();
    if (m_flight->isLive() && !m_flight->flightId().isEmpty() && hasNotes)
        save();
    else
        load();
}

void FlightNotes::load()
{
    m_site.clear();
    m_cameraDirection = NotConfirmed;
    m_markers.clear();
    setErrorText({});

    QFile file(filePath());
    if (file.exists()) {
        const bool opened = file.open(QIODevice::ReadOnly);
        const QJsonObject notes = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        if (!opened || notes.isEmpty()) {
            // Keeps the broken file: the next change would write over it.
            QFile::rename(file.fileName(), file.fileName() + QStringLiteral(".broken"));
            setErrorText(tr("The notes for this flight could not be read."));
        }
        for (const QJsonValue corner : notes[QLatin1String("site")].toArray()) {
            if (const QGeoCoordinate coordinate = coordinateFrom(corner); coordinate.isValid())
                m_site.append(coordinate);
        }
        if (m_site.size() < 3)
            m_site.clear();
        const QByteArray direction = notes[QLatin1String("cameraDirection")].toString().toLatin1();
        bool known = false;
        const int value = QMetaEnum::fromType<CameraDirection>().keyToValue(direction.constData(), &known);
        m_cameraDirection = known ? CameraDirection(value) : NotConfirmed;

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
    emit markersChanged();
    emit reloaded();
}

void FlightNotes::save()
{
    const QString path = filePath();
    if (path.isEmpty())
        return;

    QJsonArray site;
    for (const QGeoCoordinate &corner : std::as_const(m_site))
        site.append(toJson(corner));
    QJsonArray markers;
    for (const MarkerItem &marker : std::as_const(m_markers)) {
        markers.append(QJsonObject{{QStringLiteral("timeS"), marker.timeS},
                                   {QStringLiteral("place"), toJson(marker.coordinate)},
                                   {QStringLiteral("name"), marker.name},
                                   {QStringLiteral("note"), marker.note}});
    }
    const QJsonObject notes{
        {QStringLiteral("version"), 1},
        {QStringLiteral("site"), site},
        {QStringLiteral("cameraDirection"),
         QString::fromLatin1(QMetaEnum::fromType<CameraDirection>().valueToKey(m_cameraDirection))},
        {QStringLiteral("markers"), markers},
    };

    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(notes).toJson()) > 0
        && file.commit();
    setErrorText(saved ? QString() : tr("The notes could not be saved: %1").arg(file.errorString()));
}

void FlightNotes::setErrorText(const QString &text)
{
    if (m_errorText == text)
        return;
    m_errorText = text;
    emit errorTextChanged();
}
