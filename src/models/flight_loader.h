// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/flight_store.h"
#include "mavlink/plan_items.h"
#include "sources/tlog_reader.h"
#include "video/video_index.h"

#include <QByteArrayView>
#include <QString>

#include <cstdint>
#include <memory>
#include <optional>

// A video that was read from the beginning to the end, so nobody has to do it again.
struct LoadedVideo {
    QString path; // empty when there is none
    std::shared_ptr<const video::VideoIndex> index;
    // When the first picture was taken, by the clock of the flight.
    std::int64_t startUs = 0;
};

struct LoadedFlight {
    groundseen::FlightStore store;
    groundseen::TlogStats stats;
    // The route of the main vehicle, if the station sent or read one during the recording.
    std::optional<groundseen::ReadRoute> route;
    LoadedVideo video; // when the telemetry comes from it
    QString id;
    QString error; // empty on success
};

// Tells one recording from another, also when the file was renamed. Only the beginning counts,
// so a flight has its id while it is still being recorded: UdpLink reports as many bytes.
inline constexpr qsizetype kFlightIdBytes = 4096;
[[nodiscard]] QString flightIdOf(QByteArrayView recording);
// Of a video that is complete.
[[nodiscard]] QString flightIdOf(const LoadedVideo &video);

// Reads a telemetry log, a video with telemetry inside or a video with an .srt file next to it. A video
// without telemetry gives a vehicle that has said nothing.
// Slow for long flights, so call it from a worker thread.
[[nodiscard]] LoadedFlight loadFlight(const QString &path, const video::IndexProgress &progress = {});
