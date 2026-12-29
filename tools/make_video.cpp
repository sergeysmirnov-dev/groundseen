// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

// Draws the video that the camera would have filmed during a recorded flight, with the telemetry inside.
// The ground is invented: fields, roads and houses that stay where they are. With a folder of photos
// taken straight from above they lie side by side on the ground instead, and the video is in Full HD.
//
// make_video <log.tlog> <video.ts> [start, s] [length, s] [encoder] [folder] [width of a photo, m]

#include "coverage/camera_track.h"
#include "klv_writer.h"
#include "models/flight_loader.h"
#include "video_writer.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

using namespace groundseen;

namespace {

// The same number from 0 to 1 for the same place, different for its neighbours.
double randomAt(int east, int north, int kind)
{
    auto hash = std::uint32_t(east) * 374'761'393U + std::uint32_t(north) * 668'265'263U + std::uint32_t(kind) * 69'069U;
    hash = (hash ^ (hash >> 13)) * 1'274'126'177U;
    return double((hash ^ (hash >> 16)) & 0xFFFFU) / 0xFFFF;
}

QRgb brighter(const QColor &color, double factor)
{
    const auto part = [factor](int value) { return std::clamp(int(value * factor), 0, 255); };
    return qRgb(part(color.red()), part(color.green()), part(color.blue()));
}

QRgb groundColor(const GroundPoint &point)
{
    constexpr double fieldM = 70;
    const int column = int(std::floor(point.eastM / fieldM));
    const int row = int(std::floor(point.northM / fieldM));
    const double east = point.eastM - column * fieldM;
    const double north = point.northM - row * fieldM;

    // Roads run between the fields.
    if (east < 5 || north < 4)
        return std::abs(east - 2.5) < 0.15 && std::fmod(north, 6) < 3 ? qRgb(225, 225, 215) : qRgb(118, 116, 112);

    // A house with a roof of two sides in every third field.
    if (randomAt(column, row, 1) < 0.35) {
        const double x = east - 18 - 20 * randomAt(column, row, 2);
        const double y = north - 15 - 25 * randomAt(column, row, 3);
        if (x > 0 && x < 12 && y > 0 && y < 8)
            return brighter(QColor(170, 82, 62), y < 4 ? 0.8 : 1.1);
        if (x > 1 && x < 14 && y > -2 && y <= 0)
            return qRgb(52, 60, 44); // its shadow
    }
    // Trees on a coarse grid.
    const int treeColumn = int(std::floor(point.eastM / 9));
    const int treeRow = int(std::floor(point.northM / 9));
    if (randomAt(treeColumn, treeRow, 4) < 0.12) {
        const double x = point.eastM - treeColumn * 9 - 4.5;
        const double y = point.northM - treeRow * 9 - 4.5;
        const double distance = std::hypot(x, y);
        if (distance < 1.5 + 2 * randomAt(treeColumn, treeRow, 5))
            return brighter(QColor(44, 84, 42), 1 + 0.08 * (y - x));
    }
    static const QColor fields[]{{112, 134, 70}, {142, 150, 84}, {168, 152, 98}, {92, 118, 62}};
    const QColor &field = fields[int(randomAt(column, row, 6) * 3.99)];
    const double furrow = randomAt(column, row, 7) < 0.5 ? east : north;
    const double grain = randomAt(int(std::floor(point.eastM * 4)), int(std::floor(point.northM * 4)), 8);
    return brighter(field, 0.94 + 0.06 * std::sin(furrow * 2.1) + 0.06 * grain);
}

// Photos next to each other, again and again. All of them count as equally large.
struct PhotoGround {
    std::vector<QImage> photos;
    double widthM = 100;

    QRgb colorAt(const GroundPoint &point) const
    {
        const double heightM = widthM * photos.front().height() / photos.front().width();
        const int column = int(std::floor(point.eastM / widthM));
        const int row = int(std::floor(point.northM / heightM));
        const int count = int(photos.size());
        const QImage &photo = photos[std::size_t(((column + 3 * row) % count + count) % count)];
        const double x = (point.eastM / widthM - column) * photo.width() - 0.5;
        const double y = (1 - (point.northM / heightM - row)) * photo.height() - 0.5;
        const int left = std::clamp(int(x), 0, photo.width() - 2);
        const int top = std::clamp(int(y), 0, photo.height() - 2);
        const double right = std::clamp(x - left, 0.0, 1.0);
        const double down = std::clamp(y - top, 0.0, 1.0);
        const auto *upper = reinterpret_cast<const QRgb *>(photo.constScanLine(top)) + left;
        const auto *lower = reinterpret_cast<const QRgb *>(photo.constScanLine(top + 1)) + left;
        const auto mix = [&](int (*part)(QRgb)) {
            return int(std::lerp(std::lerp(double(part(upper[0])), double(part(upper[1])), right),
                                 std::lerp(double(part(lower[0])), double(part(lower[1])), right), down));
        };
        return qRgb(mix(qRed), mix(qGreen), mix(qBlue));
    }
};

QImage pictureOf(const std::optional<CameraView> &view, const QSize &size, const PhotoGround &photos)
{
    QImage picture(size, QImage::Format_RGB32);
    picture.fill(QColor(120, 118, 114)); // the takeoff place
    if (!view)
        return picture;
    uchar *pixels = picture.bits();
    const qsizetype bytesPerLine = picture.bytesPerLine();
    const int threadCount = std::max(1, int(std::thread::hardware_concurrency()) / 2);
    std::vector<std::jthread> threads;
    for (int first = 0; first < threadCount; ++first) {
        threads.emplace_back([&, first] {
            for (int y = first; y < size.height(); y += threadCount) {
                auto *line = reinterpret_cast<QRgb *>(pixels + y * bytesPerLine);
                for (int x = 0; x < size.width(); ++x) {
                    const auto place = groundOf(*view, {(x + 0.5) / size.width(), (y + 0.5) / size.height()});
                    line[x] = !place ? qRgb(178, 200, 220)
                        : photos.photos.empty() ? groundColor(*place) : photos.colorAt(*place);
                }
            }
        });
    }
    threads.clear(); // waits for all of them
    return picture;
}

std::optional<KlvTelemetry> telemetryAt(const VehicleData &vehicle, const CameraSettings &settings, std::int64_t timestampUs)
{
    const auto pose = poseAt(vehicle, settings, timestampUs);
    const AttitudeSample *attitude = vehicle.attitudes.latestAt(timestampUs);
    const CameraAngleSample *camera = vehicle.cameraAngles.latestAt(timestampUs);
    if (!pose || !pose->heightAboveSeaM || !attitude || !camera)
        return std::nullopt;
    // The tilt of the drone is left out, so the angles of the camera stay what they are in the log.
    return KlvTelemetry{.timestampUs = timestampUs,
                        .headingDeg = attitude->headingDeg,
                        .pitchDeg = 0,
                        .rollDeg = 0,
                        .latitudeDeg = pose->place.latitudeDeg,
                        .longitudeDeg = pose->place.longitudeDeg,
                        .heightM = pose->heightAboveSeaM,
                        .horizontalFovDeg = pose->horizontalFovDeg,
                        .cameraAzimuthDeg = camera->yawDeg - (camera->yawFromNorth ? attitude->headingDeg : 0),
                        .cameraElevationDeg = camera->pitchDeg,
                        .cameraRollDeg = camera->rollDeg,
                        .centerHeightM = *pose->heightAboveSeaM - pose->heightAboveHomeM};
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    QTextStream out(stdout);
    if (arguments.size() < 3) {
        out << "make_video <log.tlog> <video.ts> [start, s] [length, s] [encoder] [folder] [width of a photo, m]\n";
        return 1;
    }
    const LoadedFlight flight = loadFlight(arguments[1]);
    const VehicleData *vehicle = flight.store.mainVehicle();
    if (!flight.error.isEmpty() || !vehicle) {
        out << "Cannot read the log: " << flight.error << '\n';
        return 1;
    }
    const double startS = arguments.value(3, QStringLiteral("0")).toDouble();
    const double lengthS = arguments.value(4, QStringLiteral("60")).toDouble();

    PhotoGround photos{.widthM = arguments.value(7, QStringLiteral("100")).toDouble()};
    if (arguments.size() > 6) {
        const QDir folder(arguments[6]);
        for (const QString &name : folder.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.png")}, QDir::Files))
            photos.photos.push_back(QImage(folder.filePath(name)).convertToFormat(QImage::Format_RGB32));
        if (photos.photos.empty() || std::ranges::any_of(photos.photos, &QImage::isNull) || !(photos.widthM > 0)) {
            out << "Cannot use the photos\n";
            return 1;
        }
    }

    VideoWriter::Settings settings{.size = {1280, 720}, .bitsPerSecond = 6'000'000, .withKlv = true};
    settings.encoder = arguments.value(5, settings.encoder);
    if (!photos.photos.empty()) {
        settings.size = {1920, 1080};
        settings.bitsPerSecond = 16'000'000;
    }
    VideoWriter writer(arguments[2], settings);
    const CameraSettings camera{.imageWidthPx = settings.size.width(), .imageHeightPx = settings.size.height()};
    const LocalFrame frame = frameOf(*vehicle);
    const std::int64_t startUs = vehicle->timeRange()->startUs + std::int64_t(startS * 1e6);
    const int pictureCount = int(lengthS * settings.framesPerSecond);
    for (int number = 0; number < pictureCount; ++number) {
        const std::int64_t timestampUs = startUs + number * std::int64_t(1'000'000) / settings.framesPerSecond;
        if (number % 3 == 0) {
            const auto telemetry = telemetryAt(*vehicle, camera, timestampUs);
            if (telemetry && !writer.addKlv(klvPacketOf(*telemetry)))
                return 1;
        }
        if (!writer.addPicture(pictureOf(viewAt(*vehicle, camera, frame, timestampUs), settings.size, photos))) {
            out << "Cannot write the video\n";
            return 1;
        }
    }
    return 0;
}
