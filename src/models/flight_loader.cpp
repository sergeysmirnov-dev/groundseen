// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/flight_loader.h"

#include "core/link_quality.h"
#include "mavlink/message_decoder.h"
#include "mavlink/recorded_routes.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>

#include <algorithm>
#include <span>

using namespace groundseen;

QString flightIdOf(QByteArrayView recording)
{
    const QByteArrayView start = recording.first(std::min(recording.size(), kFlightIdBytes));
    const QByteArray hash = QCryptographicHash::hash(start, QCryptographicHash::Sha256);
    return QString::fromLatin1(hash.first(16).toHex());
}

LoadedFlight loadFlight(const QString &path)
{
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
