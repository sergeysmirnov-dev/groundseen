// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_loader.h"

#include "core/link_quality.h"
#include "mavlink/message_decoder.h"
#include "mavlink/recorded_routes.h"
#include "models/video_telemetry.h"
#include "sources/srt_reader.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>
#include <span>

using namespace groundseen;

namespace {

bool isVideo(const QString &path)
{
    static const QStringList endings{QStringLiteral("ts"),  QStringLiteral("m2ts"), QStringLiteral("mts"),
                                     QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("mp4"),
                                     QStringLiteral("mov"), QStringLiteral("mkv"),  QStringLiteral("avi")};
    return endings.contains(QFileInfo(path).suffix(), Qt::CaseInsensitive);
}

std::int64_t videoStartOf(const SrtContent &subtitles, const LoadedVideo &video)
{
    // The clock of the drone shows the local time of the place where it flew.
    const QDateTime clock = QDateTime::fromString(QString::fromStdString(subtitles.clockText), Qt::ISODateWithMs);
    if (clock.isValid())
        return clock.toMSecsSinceEpoch() * 1000 - subtitles.clockVideoTimeUs;
    return video.index->createdUs.value_or(0);
}

// DJI drones write the telemetry into a file with the same name.
bool readSubtitles(const QString &videoPath, LoadedFlight &flight)
{
    const QFileInfo video(videoPath);
    for (const QString &ending : {QStringLiteral("srt"), QStringLiteral("SRT")}) {
        QFile file(video.dir().filePath(video.completeBaseName() + QLatin1Char('.') + ending));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QByteArray text = file.readAll();
        const SrtContent subtitles = readSrt({text.constData(), std::size_t(text.size())});
        if (subtitles.entries.empty())
            return false;
        flight.video.startUs = videoStartOf(subtitles, flight.video);
        flight.store.vehicle(1) = vehicleOf(subtitles.entries, flight.video.startUs);
        flight.id = flightIdOf(text);
        return true;
    }
    return false;
}

// Two videos of one camera begin with the same bytes, but the pictures in the middle are different.
QString idOfPictures(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !file.seek(file.size() / 2))
        return {};
    return flightIdOf(file.read(kFlightIdBytes));
}

LoadedFlight loadVideo(const QString &path, const video::IndexProgress &progress)
{
    LoadedFlight flight;
    flight.video = {.path = path, .index = video::readVideoIndex(path, progress)};
    flight.error = flight.video.index->errorText;
    if (!flight.error.isEmpty())
        return flight;
    if (std::optional<VehicleData> vehicle = vehicleIn(*flight.video.index)) {
        flight.store.vehicle(1) = std::move(*vehicle);
        flight.video.startUs = firstPictureUs(*flight.video.index).value_or(0);
        // The first bytes of two videos of one camera are often the same, their telemetry is not.
        QByteArray start;
        for (const video::DataPacket &data : flight.video.index->klvPackets) {
            start += data.bytes;
            if (start.size() >= kFlightIdBytes)
                break;
        }
        flight.id = flightIdOf(start);
    } else if (!readSubtitles(path, flight)) {
        flight.video.startUs = flight.video.index->createdUs.value_or(0);
        flight.store.vehicle(1) = {};
        flight.id = idOfPictures(path);
    }
    return flight;
}

} // namespace

QString flightIdOf(QByteArrayView recording)
{
    const QByteArrayView start = recording.first(std::min(recording.size(), kFlightIdBytes));
    const QByteArray hash = QCryptographicHash::hash(start, QCryptographicHash::Sha256);
    return QString::fromLatin1(hash.first(16).toHex());
}

LoadedFlight loadFlight(const QString &path, const video::IndexProgress &progress)
{
    if (isVideo(path))
        return loadVideo(path, progress);

    LoadedFlight flight;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        flight.error = QCoreApplication::translate("FlightLoader", "Cannot open the file: %1")
                           .arg(file.errorString());
        return flight;
    }

    const QByteArray content = file.readAll();
    flight.id = flightIdOf(content);
    const std::span data(reinterpret_cast<const std::uint8_t *>(content.constData()),
                         std::size_t(content.size()));
    std::int64_t lastRecordUs = 0;
    RecordedRoutes routes;
    flight.stats = readTlog(data, [&](std::int64_t timestampUs, const mavlink_message_t &message) {
        lastRecordUs = std::max(lastRecordUs, timestampUs);
        decodeMessage(timestampUs, message, flight.store);
        routes.read(message);
    });
    const VehicleData *mainVehicle = flight.store.mainVehicle();
    for (const auto &[systemId, vehicle] : flight.store.vehicles()) {
        flight.store.vehicle(systemId).listenedUntilUs = silenceEndUs(vehicle, lastRecordUs);
        if (&vehicle == mainVehicle)
            flight.route = routes.routeOf(systemId);
    }

    if (flight.stats.messageCount == 0)
        flight.error = QCoreApplication::translate("FlightLoader", "This is not a telemetry log.");
    else if (!mainVehicle)
        flight.error =
            QCoreApplication::translate("FlightLoader", "The log contains no data from a drone.");
    return flight;
}
