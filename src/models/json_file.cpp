// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/json_file.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

std::optional<QJsonObject> readJsonFile(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return QJsonObject();
    const bool opened = file.open(QIODevice::ReadOnly);
    const QJsonObject content = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    if (opened && !content.isEmpty())
        return content;
    QFile::rename(path, path + QStringLiteral(".broken"));
    return std::nullopt;
}

QString writeJsonFile(const QString &path, const QJsonObject &content)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(content).toJson()) > 0 && file.commit())
        return {};
    return file.errorString();
}

QJsonArray jsonOf(const QGeoCoordinate &coordinate)
{
    return {coordinate.latitude(), coordinate.longitude()};
}

QJsonArray jsonOf(const QList<QGeoCoordinate> &path)
{
    QJsonArray array;
    for (const QGeoCoordinate &coordinate : path)
        array.append(jsonOf(coordinate));
    return array;
}

QGeoCoordinate coordinateFrom(const QJsonValue &value)
{
    return QGeoCoordinate(value[0].toDouble(qQNaN()), value[1].toDouble(qQNaN()));
}

QList<QGeoCoordinate> pathFrom(const QJsonValue &value)
{
    QList<QGeoCoordinate> path;
    for (const QJsonValue item : value.toArray()) {
        if (const QGeoCoordinate coordinate = coordinateFrom(item); coordinate.isValid())
            path.append(coordinate);
    }
    return path;
}
