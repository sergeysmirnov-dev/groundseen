// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/elevation.h"

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QtEndian>

#include <cstdint>
#include <functional>

// Writes heights above the sea in the format of the SRTM mission.
inline bool writeElevationFile(const QString &folder, const groundseen::ElevationSquare &square,
                               const std::function<double(const groundseen::GeoPoint &)> &heightAt)
{
    constexpr int side = 1201;
    QByteArray bytes(side * side * 2, Qt::Uninitialized);
    char *next = bytes.data();
    for (int row = 0; row < side; ++row) {
        for (int column = 0; column < side; ++column, next += 2) {
            const double height = heightAt({square.southDeg + 1 - row / double(side - 1),
                                            square.westDeg + column / double(side - 1)});
            qToBigEndian<std::int16_t>(std::int16_t(qRound(height)), next);
        }
    }
    QFile file(folder + QLatin1Char('/') + QString::fromStdString(groundseen::elevationFileName(square)));
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
