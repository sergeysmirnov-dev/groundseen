// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/map_options.h"

#include "models/ground_reader.h"

#include <QDir>

#include <algorithm>

namespace {

constexpr int kServerMaximumZoom = 19;

// Names of folders that are numbers, from low to high.
QList<int> numbersIn(const QDir &folder)
{
    QList<int> numbers;
    for (const QString &name : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isNumber = false;
        const int number = name.toInt(&isNumber);
        if (isNumber)
            numbers.append(number);
    }
    std::ranges::sort(numbers);
    return numbers;
}

// The part before the zoom, empty when the tiles are not in a folder.
QString folderOf(const QString &tileUrl)
{
    return QUrl(tileUrl.section(QStringLiteral("{z}"), 0, 0)).toLocalFile();
}

} // namespace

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
    if (url.isLocalFile()) {
        return numbersIn(QDir(folderOf(tileUrl))).isEmpty() ? tr("There are no map tiles in this folder.")
                                                            : QString();
    }
    const bool isWeb = url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http");
    if (!url.isValid() || !isWeb || url.host().isEmpty())
        return tr("This is not a web address.");
    return {};
}

QString MapOptions::tileUrlOfFolder(const QUrl &folder)
{
    const QDir root(folder.toLocalFile());
    for (const int zoom : numbersIn(root)) {
        const QDir columns(root.filePath(QString::number(zoom)));
        for (const int column : numbersIn(columns)) {
            const QStringList tiles =
                QDir(columns.filePath(QString::number(column)))
                    .entryList({QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")},
                               QDir::Files);
            if (tiles.isEmpty())
                continue;
            return QString::fromLatin1(folder.adjusted(QUrl::StripTrailingSlash).toEncoded())
                + QStringLiteral("/{z}/{x}/{y}.") + tiles.first().section(QLatin1Char('.'), -1);
        }
    }
    return {};
}

QString MapOptions::elevationPathOf(const QUrl &folder)
{
    const QString path = folder.toLocalFile();
    return !path.isEmpty() && !QDir(path).entryList({QStringLiteral("*.hgt")}, QDir::Files).isEmpty() ? path : QString();
}

int MapOptions::maximumZoom() const
{
    const QString folder = folderOf(m_tileUrl);
    const QList<int> zooms = folder.isEmpty() ? QList<int>() : numbersIn(QDir(folder));
    return zooms.isEmpty() ? kServerMaximumZoom : zooms.last();
}

QString MapOptions::elevationSource() const
{
    return m_elevationFolder.isEmpty() && m_heightsFromInternet ? GroundRequest::fromInternet : m_elevationFolder;
}
