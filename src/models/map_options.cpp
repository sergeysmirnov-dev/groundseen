// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/map_options.h"

#include <QUrl>

MapOptions::MapOptions(QObject *parent) : QObject(parent) {}

QString MapOptions::tileUrlProblem(const QString &tileUrl)
{
    QString example = tileUrl;
    for (const QString &part : {QStringLiteral("{z}"), QStringLiteral("{x}"), QStringLiteral("{y}")}) {
        if (!tileUrl.contains(part))
            return tr("The address needs {z}, {x} and {y}: the server puts the zoom and the place there.");
        example.replace(part, QStringLiteral("1"));
    }
    const QUrl url(example, QUrl::StrictMode);
    const bool isWeb = url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http");
    if (!url.isValid() || !isWeb || url.host().isEmpty())
        return tr("This is not a web address.");
    return {};
}
