// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/height_pictures.h"

#include "core/elevation.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStandardPaths>

#include <chrono>
#include <cmath>

using namespace groundseen;

namespace {

constexpr auto kLongestWait = std::chrono::seconds(20);

bool isPicture(const QImage &image)
{
    return image.size() == QSize(kHeightPictureSide, kHeightPictureSide);
}

} // namespace

// Terrain Tiles, open data in the cloud of Amazon. No key and no account.
QString HeightDownload::address =
    QStringLiteral("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%1/%2/%3.png");

QString HeightPictures::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/heights");
}

QString HeightPictures::fileOf(const QPoint &square)
{
    return QStringLiteral("%1/%2/%3/%4.png").arg(folder()).arg(kHeightPictureZoom).arg(square.x()).arg(square.y());
}

std::optional<double> HeightPictures::heightM(const GeoPoint &place)
{
    const MapPoint point = heightPointOf(place);
    const int west = int(std::floor(point.column));
    const int north = int(std::floor(point.row));
    const auto northWest = pointM(west, north);
    const auto northEast = pointM(west + 1, north);
    const auto southWest = pointM(west, north + 1);
    const auto southEast = pointM(west + 1, north + 1);
    if (!northWest || !northEast || !southWest || !southEast)
        return std::nullopt;
    const double east = point.column - west;
    return std::lerp(std::lerp(*northWest, *northEast, east), std::lerp(*southWest, *southEast, east), point.row - north);
}

std::optional<double> HeightPictures::pointM(int column, int row)
{
    const Square square{column / kHeightPictureSide, row / kHeightPictureSide};
    auto known = m_pictures.find(square);
    if (known == m_pictures.end()) {
        known = m_pictures.emplace(square, std::vector<float>()).first;
        const QImage image = QImage(fileOf({square.first, square.second})).convertToFormat(QImage::Format_RGB888);
        if (isPicture(image)) {
            known->second.reserve(std::size_t(kHeightPictureSide) * kHeightPictureSide);
            for (int y = 0; y < kHeightPictureSide; ++y) {
                const uchar *line = image.constScanLine(y);
                for (int x = 0; x < kHeightPictureSide; ++x)
                    known->second.push_back(float(heightOfColorM(line[3 * x], line[3 * x + 1], line[3 * x + 2])));
            }
        }
    }
    if (known->second.empty())
        return std::nullopt;
    return known->second[std::size_t(row % kHeightPictureSide) * kHeightPictureSide
                         + std::size_t(column % kHeightPictureSide)];
}

QList<QPoint> HeightPictures::missing() const
{
    QList<QPoint> missing;
    for (const auto &[square, heights] : m_pictures) {
        if (heights.empty())
            missing.append({square.first, square.second});
    }
    return missing;
}

void HeightDownload::load(const QList<QPoint> &squares)
{
    cancel();
    m_waitingCount = int(squares.size());
    for (const QPoint &square : squares) {
        QNetworkRequest request(QUrl(address.arg(kHeightPictureZoom).arg(square.x()).arg(square.y())));
        request.setTransferTimeout(kLongestWait);
        QNetworkReply *reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, square, number = m_request] {
            reply->deleteLater();
            if (number != m_request)
                return;
            const QByteArray bytes = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
            if (isPicture(QImage::fromData(bytes))) {
                const QString path = HeightPictures::fileOf(square);
                QDir().mkpath(QFileInfo(path).path());
                QSaveFile file(path);
                if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size())
                    file.commit();
            }
            if (--m_waitingCount == 0)
                emit finished();
        });
    }
}

void HeightDownload::cancel()
{
    ++m_request;
    m_waitingCount = 0;
}
