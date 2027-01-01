// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_notes.h"

#include "models/json_file.h"

#include <QMetaEnum>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

using namespace groundseen;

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

FlightNotes::Camera cameraFrom(const QJsonObject &notes)
{
    FlightNotes::Camera camera{
        .direction = enumFrom(notes[QLatin1String("cameraDirection")], FlightNotes::NotConfirmed),
        .filming = enumFrom(notes[QLatin1String("filming")], FlightNotes::NotChosen),
        .site = pathFrom(notes[QLatin1String("site")])};
    for (const QJsonValue video : notes[QLatin1String("videos")].toArray()) {
        if (!video[QLatin1String("path")].toString().isEmpty()) {
            camera.videos.append({.path = video[QLatin1String("path")].toString(),
                                  .byHandS = video[QLatin1String("byHandS")].toDouble(qQNaN()),
                                  .startS = video[QLatin1String("startS")].toDouble(),
                                  .endS = video[QLatin1String("endS")].toDouble(),
                                  .recordedUs = video[QLatin1String("recordedUs")].toInteger()});
        }
    }
    for (const QJsonValue video : notes[QLatin1String("watched")].toArray()) {
        FlightNotes::Watched watched{.path = video[QLatin1String("path")].toString(),
                                     .startS = video[QLatin1String("startS")].toDouble()};
        // Seconds in pairs: the beginning and the end of a part.
        const QJsonArray seconds = video[QLatin1String("seconds")].toArray();
        for (qsizetype i = 0; i + 1 < seconds.size(); i += 2) {
            const TimeRange range{std::llround(seconds[i].toDouble() * 1e6), std::llround(seconds[i + 1].toDouble() * 1e6)};
            if (range.startUs < range.endUs)
                addRange(watched.ranges, range);
        }
        if (!watched.path.isEmpty() && !watched.ranges.empty())
            camera.watched.append(watched);
    }
    if (camera.site.size() < 3)
        camera.site.clear();
    return camera;
}

} // namespace

FlightNotes::FlightNotes(QObject *parent) : QObject(parent) {}

FlightNotes::Camera FlightNotes::savedCamera(const QString &flightId)
{
    return cameraFrom(readJsonFile(filePath(flightId)).value_or(QJsonObject()));
}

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

void FlightNotes::setAddedFlights(const QStringList &paths)
{
    QStringList unique = paths;
    unique.removeDuplicates();
    if (m_addedFlights == unique)
        return;
    m_addedFlights = unique;
    emit addedFlightsChanged();
    save();
}

void FlightNotes::setVideos(const QList<Video> &videos)
{
    m_videos = videos;
    emit videosChanged();
    save();
}

void FlightNotes::addWatched(const QString &path, double startS, const TimeRange &range)
{
    auto item = std::ranges::find(m_watched, path, &Watched::path);
    if (item == m_watched.end())
        item = m_watched.insert(m_watched.end(), {.path = path});
    item->startS = startS;
    addRange(item->ranges, range);
    save();
    emit watchedChanged();
}

void FlightNotes::clearWatched(const QString &path)
{
    if (m_watched.removeIf([&path](const Watched &item) { return item.path == path; }) == 0)
        return;
    save();
    emit watchedChanged();
}

void FlightNotes::addMarker(const QGeoCoordinate &coordinate, double timeS, const QString &name,
                            const QString &note, MarkerKind kind)
{
    addMarkers({{.timeS = timeS, .coordinate = coordinate, .name = name, .note = note, .kind = kind}});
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
                                .note = marker.note.trimmed(),
                                .kind = marker.kind});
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

QString FlightNotes::filePath(const QString &flightId)
{
    if (flightId.isEmpty())
        return {};
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return folder + QStringLiteral("/flights/") + flightId + QStringLiteral(".json");
}

void FlightNotes::followFlight()
{
    // The first notes of a live flight are older than the id of its recording.
    const bool hasNotes = !m_site.isEmpty() || m_cameraDirection != NotConfirmed || m_filming != NotChosen
        || !m_addedFlights.isEmpty() || !m_videos.isEmpty() || !m_markers.isEmpty();
    if (m_flight->isReceived() && m_flight->isLoaded() && hasNotes)
        save();
    else
        load();
}

void FlightNotes::load()
{
    m_site.clear();
    m_cameraDirection = NotConfirmed;
    m_filming = NotChosen;
    m_addedFlights.clear();
    m_videos.clear();
    m_watched.clear();
    m_markers.clear();
    setErrorText({});

    const std::optional<QJsonObject> saved = readJsonFile(filePath());
    if (!saved)
        setErrorText(tr("The notes for this flight could not be read."));
    if (saved && !saved->isEmpty()) {
        const QJsonObject &notes = *saved;
        const Camera camera = cameraFrom(notes);
        m_site = camera.site;
        m_cameraDirection = camera.direction;
        m_filming = camera.filming;
        for (const QJsonValue path : notes[QLatin1String("addedFlights")].toArray()) {
            if (!path.toString().isEmpty())
                m_addedFlights.append(path.toString());
        }
        m_videos = camera.videos;
        m_watched = camera.watched;

        for (const QJsonValue marker : notes[QLatin1String("markers")].toArray()) {
            const QGeoCoordinate coordinate = coordinateFrom(marker[QLatin1String("place")]);
            const double timeS = marker[QLatin1String("timeS")].toDouble(qQNaN());
            if (coordinate.isValid() && std::isfinite(timeS)) {
                m_markers.append({.timeS = timeS,
                                  .coordinate = coordinate,
                                  .name = marker[QLatin1String("name")].toString(),
                                  .note = marker[QLatin1String("note")].toString(),
                                  .kind = std::clamp(marker[QLatin1String("kind")].toInt(), int(Place), int(Clue))});
            }
        }
        std::ranges::stable_sort(m_markers, {}, &MarkerItem::timeS);
    }
    emit siteChanged();
    emit cameraDirectionChanged();
    emit filmingChanged();
    emit addedFlightsChanged();
    emit videosChanged();
    emit watchedChanged();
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
                                   {QStringLiteral("note"), marker.note},
                                   {QStringLiteral("kind"), marker.kind}});
    }
    QJsonArray videos;
    for (const Video &item : std::as_const(m_videos)) {
        QJsonObject video{{QStringLiteral("path"), item.path},
                          {QStringLiteral("startS"), item.startS},
                          {QStringLiteral("endS"), item.endS}};
        if (std::isfinite(item.byHandS))
            video.insert(QStringLiteral("byHandS"), item.byHandS);
        if (item.recordedUs != 0)
            video.insert(QStringLiteral("recordedUs"), qint64(item.recordedUs));
        videos.append(video);
    }
    QJsonArray watched;
    for (const Watched &item : std::as_const(m_watched)) {
        QJsonArray seconds;
        for (const TimeRange &range : item.ranges) {
            seconds.append(double(range.startUs) / 1e6);
            seconds.append(double(range.endUs) / 1e6);
        }
        watched.append(QJsonObject{{QStringLiteral("path"), item.path},
                                   {QStringLiteral("startS"), item.startS},
                                   {QStringLiteral("seconds"), seconds}});
    }
    const QJsonObject notes{
        {QStringLiteral("version"), 1},
        {QStringLiteral("site"), jsonOf(m_site)},
        {QStringLiteral("cameraDirection"), nameOf(m_cameraDirection)},
        {QStringLiteral("filming"), nameOf(m_filming)},
        {QStringLiteral("addedFlights"), QJsonArray::fromStringList(m_addedFlights)},
        {QStringLiteral("videos"), videos},
        {QStringLiteral("watched"), watched},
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
