// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QSize>

#include <cstdint>
#include <optional>

// What other programs need to put a picture on a map. All of it goes into the JPEG file as Exif.
struct PhotoTags {
    std::int64_t takenUs = 0; // Unix time
    QSize size;
    std::optional<double> horizontalFovDeg;

    double latitudeDeg = 0;
    double longitudeDeg = 0;
    std::optional<double> heightAboveSeaM;
    std::optional<double> directionDeg; // of the camera, from the north
};

// The same file with the tags. Empty when this is not a JPEG file.
[[nodiscard]] QByteArray withTags(const QByteArray &jpeg, const PhotoTags &tags);
