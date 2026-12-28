// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/ground_reader.h"

#include "core/elevation.h"

#include <QDir>
#include <QFile>
#include <QFuture>
#include <QPromise>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>
#include <vector>

using namespace groundseen;

namespace {

constexpr double kStepM = 30; // like the finer kind of files
// A camera can see this far beyond the track.
constexpr double kMarginM = 2'000;
constexpr double kMaxPoints = 2e6;

class ElevationFolder
{
public:
    explicit ElevationFolder(const QString &path) : m_folder(path) {}

    // Null when there is no such file.
    const ElevationTile *tileAt(const GeoPoint &place)
    {
        const ElevationSquare square = squareOf(place);
        const auto key = std::pair(square.southDeg, square.westDeg);
        const auto known = m_tiles.find(key);
        if (known != m_tiles.end())
            return known->second ? &*known->second : nullptr;
        std::optional<ElevationTile> &tile = m_tiles[key];
        QFile file(m_folder.filePath(QString::fromStdString(elevationFileName(square))));
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = file.readAll();
            tile = ElevationTile::parse(
                square, {reinterpret_cast<const std::uint8_t *>(bytes.constData()), std::size_t(bytes.size())});
        }
        return tile ? &*tile : nullptr;
    }

    std::optional<double> heightM(const GeoPoint &place)
    {
        const ElevationTile *tile = tileAt(place);
        return tile ? tile->heightM(place) : std::nullopt;
    }

private:
    QDir m_folder;
    std::map<std::pair<int, int>, std::optional<ElevationTile>> m_tiles;
};

// Takes the height of a neighbour for points without their own.
void fillHoles(std::vector<float> &heights)
{
    const auto fill = [](auto first, auto last) {
        float known = std::numeric_limits<float>::quiet_NaN();
        for (; first != last; ++first) {
            if (std::isnan(*first))
                *first = known;
            else
                known = *first;
        }
    };
    fill(heights.begin(), heights.end());
    fill(heights.rbegin(), heights.rend());
}

} // namespace

GroundResult readGround(const GroundRequest &request)
{
    GroundResult result{.ground = std::make_shared<const Ground>()};
    const GroundPoint southWest{request.southWest.eastM - kMarginM, request.southWest.northM - kMarginM};
    const double widthM = request.northEast.eastM + kMarginM - southWest.eastM;
    const double lengthM = request.northEast.northM + kMarginM - southWest.northM;
    if (!(widthM > 0) || !(lengthM > 0))
        return result;
    const double stepM = std::max(kStepM, std::sqrt(widthM * lengthM / kMaxPoints));
    const int columns = int(std::ceil(widthM / stepM)) + 1;
    const int rows = int(std::ceil(lengthM / stepM)) + 1;

    ElevationFolder folder(request.folder);
    const double homeM =
        request.takeoff ? folder.heightM(*request.takeoff).value_or(request.homeAboveSeaM) : request.homeAboveSeaM;
    std::vector<float> heights;
    heights.reserve(std::size_t(columns) * std::size_t(rows));
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const GroundPoint point{southWest.eastM + column * stepM, southWest.northM + row * stepM};
            const GeoPoint place = request.frame.toGeo(point);
            const bool isNeeded = point.eastM >= request.southWest.eastM - stepM
                && point.eastM <= request.northEast.eastM + stepM && point.northM >= request.southWest.northM - stepM
                && point.northM <= request.northEast.northM + stepM;
            if (isNeeded && !folder.tileAt(place)) {
                result.missingFile = QString::fromStdString(elevationFileName(squareOf(place)));
                return result;
            }
            const std::optional<double> heightM = folder.heightM(place);
            heights.push_back(heightM ? float(*heightM - homeM) : std::numeric_limits<float>::quiet_NaN());
        }
    }
    fillHoles(heights);
    if (!std::isnan(heights.front()))
        result.ground = std::make_shared<const Ground>(southWest, stepM, columns, std::move(heights));
    return result;
}

void GroundReader::request(const GroundRequest &request)
{
    auto promise = std::make_shared<QPromise<GroundResult>>();
    promise->future().then(this, [this, number = ++m_lastRequest](QFuture<GroundResult> result) {
        if (number == m_lastRequest)
            emit finished(result.takeResult());
    });
    QThreadPool::globalInstance()->start([promise, request] {
        promise->start();
        promise->addResult(readGround(request));
        promise->finish();
    });
}
