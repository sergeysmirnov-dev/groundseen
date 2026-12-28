// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QGeoCoordinate>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

// Small files in the data folder of the program that keep the work of the user.

// Empty when the file is damaged. It is then renamed: the next save would write over it.
// A missing file gives an empty object.
[[nodiscard]] std::optional<QJsonObject> readJsonFile(const QString &path);
// Returns the reason of a failure, empty after success. The old file survives a failure.
[[nodiscard]] QString writeJsonFile(const QString &path, const QJsonObject &content);

[[nodiscard]] QJsonArray jsonOf(const QGeoCoordinate &coordinate);
[[nodiscard]] QJsonArray jsonOf(const QList<QGeoCoordinate> &path);
// Invalid when the value is broken.
[[nodiscard]] QGeoCoordinate coordinateFrom(const QJsonValue &value);
// Without the broken ones.
[[nodiscard]] QList<QGeoCoordinate> pathFrom(const QJsonValue &value);
