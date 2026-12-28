// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"
#include "mavlink/plan_items.h"
#include "sources/tlog_reader.h"

#include <QByteArrayView>
#include <QString>

#include <optional>

struct LoadedFlight {
    groundseen::FlightStore store;
    groundseen::TlogStats stats;
    // The route of the main vehicle, if the station sent or read one during the recording.
    std::optional<groundseen::ReadRoute> route;
    QString id;
    QString error; // empty on success
};

// Tells one recording from another, also when the file was renamed. Only the beginning counts,
// so a flight has its id while it is still being recorded: UdpLink reports as many bytes.
inline constexpr qsizetype kFlightIdBytes = 4096;
[[nodiscard]] QString flightIdOf(QByteArrayView recording);

// Reads a whole log file. Slow for long flights, so call it from a worker thread.
[[nodiscard]] LoadedFlight loadFlight(const QString &path);
