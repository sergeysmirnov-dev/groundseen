// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/coverage_check.h"

#include "core/flight_summary.h"
#include "coverage/place_history.h"
#include "coverage/site_route.h"
#include "models/number_text.h"

#include <QFuture>
#include <QPromise>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

using namespace groundseen;

namespace {

// The local grid is exact enough within this distance, and farther sites are different ones.
constexpr double kMaxDistanceM = 20'000;

CameraMount mountOf(FlightNotes::CameraDirection direction)
{
    switch (direction) {
    case FlightNotes::FixedDown:
        return CameraMount::FixedDown;
    case FlightNotes::StraightDown:
        return CameraMount::StraightDown;
    case FlightNotes::NotConfirmed:
    case FlightNotes::FromLog:
        break;
    }
    return CameraMount::Gimbal;
}

double homeAboveSeaM(const VehicleData &vehicle)
{
    if (vehicle.motion.samples().empty())
        return 0;
    const MotionSample &motion = vehicle.motion.samples().front();
    const double heightM = motion.altitudeAboveSeaM - motion.altitudeAboveHomeM;
    return std::isfinite(heightM) ? heightM : 0;
}

// A camera that films makes its video longer all the time.
bool isLonger(const QList<TimelineSpan> &before, const QList<TimelineSpan> &now)
{
    return std::ranges::equal(before, now, [](const TimelineSpan &old, const TimelineSpan &span) {
        return old.name == span.name && old.startS == span.startS && old.endS <= span.endS;
    });
}

bool isNear(const VehicleData &flight, const VehicleData &other)
{
    if (flight.positions.samples().empty() || other.positions.samples().empty())
        return false;
    return distanceM(flight.positions.samples().front(), other.positions.samples().front()) <= kMaxDistanceM;
}

QGeoCoordinate coordinateOf(const GeoPoint &point)
{
    return QGeoCoordinate(point.latitudeDeg, point.longitudeDeg);
}

GroundPoint groundPointOf(const LocalFrame &frame, const QGeoCoordinate &coordinate)
{
    return frame.toGround({coordinate.latitude(), coordinate.longitude()});
}

QRgb translucent(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return qPremultiply(color.rgba());
}

// Missed cells are striped, so that they differ from the others not only in color.
QImage imageOf(const CoverageGrid &grid, double requiredCmPerPixel, bool showMissed)
{
    const QRgb detailed = translucent(CoverageColors::detailed, 105);
    const QRgb coarse = translucent(CoverageColors::coarse, 120);
    const QRgb missed[] = {translucent(CoverageColors::missed, 190),
                           translucent(CoverageColors::missed, 90)};

    QImage image(grid.columns, grid.rows, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    auto cell = grid.cmPerPixel.begin();
    for (int row = 0; row < grid.rows; ++row) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(row));
        for (int column = 0; column < grid.columns; ++column, ++cell) {
            if (std::isnan(*cell))
                continue;
            if (!std::isinf(*cell))
                line[column] = *cell <= requiredCmPerPixel ? detailed : coarse;
            else if (showMissed)
                line[column] = missed[(row + column) / 3 % 2];
        }
    }
    return image;
}

bool isFilmedAt(const CoverageGrid &grid, const GroundPoint &place)
{
    const double column = std::floor((place.eastM - grid.northWest.eastM) / grid.cellM);
    const double row = std::floor((grid.northWest.northM - place.northM) / grid.cellM);
    return column >= 0 && row >= 0 && column < grid.columns && row < grid.rows
        && std::isfinite(grid.cmPerPixel[std::size_t(row) * std::size_t(grid.columns) + std::size_t(column)]);
}

// The filmed area that is not in the other grid.
double areaOutsideM2(const CoverageGrid &grid, const CoverageGrid &other)
{
    std::size_t cells = 0;
    for (int row = 0; row < grid.rows; ++row) {
        for (int column = 0; column < grid.columns; ++column) {
            const GroundPoint place = grid.centerOf(column, row);
            if (isFilmedAt(grid, place) && !isFilmedAt(other, place))
                ++cells;
        }
    }
    return double(cells) * grid.cellM * grid.cellM;
}

// Darker than the map around it and with a white edge, readable on a light map and on photos. It has no
// color of its own: every color already means something on the map. Places of the clear grid are not
// darkened, their colors have to be seen.
QImage zoneImageOf(const CoverageGrid &grid, const CoverageGrid &clear)
{
    constexpr int borderCells = 2;
    const QRgb border = translucent(Qt::white, 255);
    const QRgb inside = translucent(QColor(0x14, 0x18, 0x1d), 80);
    const auto isFilmed = [&grid](int column, int row) {
        return column >= 0 && row >= 0 && column < grid.columns && row < grid.rows
            && std::isfinite(grid.cmPerPixel[std::size_t(row) * grid.columns + column]);
    };
    const auto isBorder = [&](int column, int row) {
        for (int step = 1; step <= borderCells; ++step) {
            if (!isFilmed(column - step, row) || !isFilmed(column + step, row) || !isFilmed(column, row - step)
                || !isFilmed(column, row + step))
                return true;
        }
        return false;
    };
    QImage image(grid.columns, grid.rows, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    for (int row = 0; row < grid.rows; ++row) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(row));
        for (int column = 0; column < grid.columns; ++column) {
            if (isFilmed(column, row))
                line[column] = isBorder(column, row) ? border : isFilmedAt(clear, grid.centerOf(column, row)) ? 0 : inside;
        }
    }
    return image;
}

std::vector<TimeRange> rangesOfVideos(const QList<FlightNotes::Video> &videos, std::int64_t flightStartUs)
{
    std::vector<TimeRange> ranges;
    for (const FlightNotes::Video &video : videos) {
        if (video.startS < video.endS)
            ranges.push_back({flightStartUs + std::llround(video.startS * 1e6),
                              flightStartUs + std::llround(video.endS * 1e6)});
    }
    return ranges;
}

std::vector<TimeRange> watchedRanges(const FlightNotes::Camera &camera, std::int64_t flightStartUs)
{
    std::vector<TimeRange> ranges;
    for (const FlightNotes::Watched &watched : camera.watched) {
        // The start of the video may have been corrected after somebody watched it.
        const auto video = std::ranges::find(camera.videos, watched.path, &FlightNotes::Video::path);
        const double startS = video != camera.videos.end() && video->startS < video->endS ? video->startS : watched.startS;
        const std::int64_t videoStartUs = flightStartUs + std::llround(startS * 1e6);
        for (const TimeRange &range : watched.ranges)
            ranges.push_back({videoStartUs + range.startUs, videoStartUs + range.endUs});
    }
    return ranges;
}

// Two cameras may film at once.
double lengthS(std::vector<TimeRange> ranges)
{
    std::ranges::sort(ranges, {}, &TimeRange::startUs);
    std::int64_t lengthUs = 0;
    std::int64_t countedUntilUs = std::numeric_limits<std::int64_t>::min();
    for (const TimeRange &range : ranges) {
        lengthUs += std::max<std::int64_t>(range.endUs - std::max(range.startUs, countedUntilUs), 0);
        countedUntilUs = std::max(countedUntilUs, range.endUs);
    }
    return double(lengthUs) / 1e6;
}

QString lengthText(const std::vector<TimeRange> &ranges)
{
    const int seconds = int(std::lround(lengthS(ranges)));
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

CoverageCheck::CoverageCheck(QObject *parent)
    : QObject(parent), m_tracks(std::make_shared<const std::vector<CameraTrack>>(1)), m_counted(1),
      m_videoTracks(std::make_shared<const std::vector<CameraTrack>>()),
      m_ground(std::make_shared<const Ground>())
{
    // Photos have their own size.
    connect(this, &CoverageCheck::filmingChanged, this, &CoverageCheck::cameraChanged);
    connect(this, &CoverageCheck::flightChanged, this, &CoverageCheck::cameraChanged);
    connect(&m_added, &AddedFlights::changed, this, &CoverageCheck::followAdded);
    connect(&m_groundReader, &GroundReader::finished, this, &CoverageCheck::takeGround);
    m_growTimer.setSingleShot(true);
    connect(&m_growTimer, &QTimer::timeout, this, &CoverageCheck::grow);
}

void CoverageCheck::setNotes(FlightNotes *notes)
{
    if (m_notes == notes)
        return;
    if (m_notes) {
        m_notes->disconnect(this);
        if (m_notes->flight())
            m_notes->flight()->disconnect(this);
    }
    m_notes = notes;
    if (m_notes) {
        connect(m_notes, &FlightNotes::reloaded, this, [this] {
            clearPlace();
            m_known.reset();
            m_grid = {};
            m_videoZone = {};
            showGrid();
            emit flightChanged();
            resetGround();
        });
        connect(m_notes, &FlightNotes::siteChanged, this, &CoverageCheck::requestUpdate);
        connect(m_notes, &FlightNotes::cameraDirectionChanged, this, &CoverageCheck::requestUpdate);
        connect(m_notes, &FlightNotes::cameraDirectionChanged, this, &CoverageCheck::directionChanged);
        connect(m_notes, &FlightNotes::filmingChanged, this, &CoverageCheck::requestUpdate);
        connect(m_notes, &FlightNotes::filmingChanged, this, &CoverageCheck::filmingChanged);
        connect(m_notes, &FlightNotes::addedFlightsChanged, this,
                [this] { m_added.setPaths(m_notes->addedFlights()); });
        connect(m_notes, &FlightNotes::flightChanged, this, &CoverageCheck::followFlight);
        followFlight();
        m_added.setPaths(m_notes->addedFlights());
    }
    emit notesChanged();
    emit flightChanged();
    emit directionChanged();
    emit filmingChanged();
    resetGround();
}

void CoverageCheck::followFlight()
{
    FlightReplay *flight = m_notes->flight();
    if (!flight)
        return;
    connect(flight, &FlightReplay::positionChanged, this, &CoverageCheck::updateFrame, Qt::UniqueConnection);
    connect(flight, &FlightReplay::dataChanged, this, &CoverageCheck::followData, Qt::UniqueConnection);
    connect(flight, &FlightReplay::liveChanged, this, &CoverageCheck::requestUpdate, Qt::UniqueConnection);
}

CoverageCheck::Known CoverageCheck::known() const
{
    return {.anglesInLog = anglesInLog(),
            .headingIsCourse = isHeadingCourse(),
            .fovInLog = fovInLog(),
            .zoomNotReported = isZoomNotReported(),
            .photoCount = photoCount(),
            .fovDeg = currentFovDeg(),
            .direction = cameraDirection(),
            .filming = filming()};
}

void CoverageCheck::followData()
{
    constexpr double maxMoveM = 1'000; // half of what is read around the track
    if (!m_notes->flight()->isLive())
        return;
    // The first camera angles and photos may arrive long after the first packet.
    if (const Known now = known(); m_known != now) {
        m_known = now;
        emit flightChanged();
        emit directionChanged();
        emit filmingChanged();
    }
    const QGeoCoordinate latest = m_notes->flight()->latestCoordinate();
    if (!m_elevationFolder.isEmpty() && latest.isValid()
        && (!m_groundReadAt || m_groundReadAt->distanceTo(latest) > maxMoveM)) {
        requestGround();
    }
    grow();
}

// Counts what was added, again and again, with a rest that depends on how long it takes. What the worker
// is counting stays right: thrown away, a long flight would never show anything.
void CoverageCheck::grow()
{
    constexpr qint64 minRestMs = 2'000;
    if (m_updatePending || m_running) {
        m_grown = true;
        return;
    }
    const qint64 restMs = m_sinceFinish.isValid() ? std::max(minRestMs, 2 * m_lastDurationMs) - m_sinceFinish.elapsed() : 0;
    if (restMs > 0) {
        if (!m_growTimer.isActive())
            m_growTimer.start(int(restMs));
        return;
    }
    m_growing = true;
    update();
}

void CoverageCheck::addFlights(const QList<QUrl> &files)
{
    if (!m_notes)
        return;
    QStringList paths = m_notes->addedFlights();
    for (const QUrl &file : files)
        paths.append(file.toLocalFile());
    m_siteWanted = true;
    m_notes->setAddedFlights(paths);
}

void CoverageCheck::removeFlight(int index)
{
    QStringList paths = m_notes ? m_notes->addedFlights() : QStringList();
    if (index < 0 || index >= paths.size())
        return;
    paths.removeAt(index);
    m_notes->setAddedFlights(paths);
}

void CoverageCheck::followAdded()
{
    showAdded();
    if (m_siteWanted && m_notes->site().isEmpty()) {
        const auto &flights = m_added.flights();
        const auto withSite =
            std::ranges::find_if(flights, [](const auto &flight) { return !flight.camera.site.isEmpty(); });
        if (withSite != flights.end())
            m_notes->setSite(withSite->camera.site);
    }
    if (!m_added.isReading())
        m_siteWanted = false;
    if (m_elevationFolder.isEmpty())
        requestUpdate();
    else
        resetGround(); // the ground is needed under all flights
}

void CoverageCheck::showAdded()
{
    QList<AddedFlightItem> items;
    for (const AddedFlights::Flight &flight : m_added.flights())
        items.append({.name = flight.name(), .startText = flight.startText(), .state = flight.state});
    if (m_addedItems == items)
        return;
    m_addedItems = items;
    emit addedFlightsChanged();
}

const VehicleData *CoverageCheck::vehicle() const
{
    return m_notes && m_notes->flight() ? m_notes->flight()->vehicle() : nullptr;
}

bool CoverageCheck::anglesInLog() const
{
    return vehicle() && !vehicle()->cameraAngles.samples().empty();
}

bool CoverageCheck::isHeadingCourse() const
{
    return vehicle() && vehicle()->headingIsCourse;
}

bool CoverageCheck::fovInLog() const
{
    return vehicle() && !vehicle()->cameraFovs.samples().empty();
}

FlightNotes::CameraDirection CoverageCheck::cameraDirection() const
{
    const auto chosen = m_notes ? m_notes->cameraDirection() : FlightNotes::NotConfirmed;
    return chosen == FlightNotes::NotConfirmed && anglesInLog() ? FlightNotes::FromLog : chosen;
}

int CoverageCheck::photoCount() const
{
    return vehicle() ? int(vehicle()->photos.samples().size()) : 0;
}

FlightNotes::Filming CoverageCheck::filming() const
{
    const auto chosen = m_notes ? m_notes->filming() : FlightNotes::NotChosen;
    if ((chosen == FlightNotes::OnlyVideo || chosen == FlightNotes::OnlyWatched) && !m_videoSpans.isEmpty())
        return chosen;
    return photoCount() == 0 || chosen == FlightNotes::WholeFlight ? FlightNotes::WholeFlight : FlightNotes::OnlyPhotos;
}

double CoverageCheck::currentFovDeg() const
{
    return m_camera.fovFromLog && fovInLog() ? vehicle()->cameraFovs.samples().back().horizontalDeg
                                             : m_camera.horizontalFovDeg;
}

double CoverageCheck::withoutPositionS() const
{
    return std::transform_reduce(m_tracks->begin(), m_tracks->end(), 0.0, std::plus(),
                                 [](const CameraTrack &track) { return track.withoutPositionS; });
}

double CoverageCheck::withoutAngleS() const
{
    return std::transform_reduce(m_tracks->begin(), m_tracks->end(), 0.0, std::plus(),
                                 [](const CameraTrack &track) { return track.withoutAngleS; });
}

int CoverageCheck::photosWithoutAngle() const
{
    return std::transform_reduce(m_tracks->begin(), m_tracks->end(), 0, std::plus(),
                                 [](const CameraTrack &track) { return track.photosWithoutAngle; });
}

bool CoverageCheck::isZoomNotReported() const
{
    return vehicle() && groundseen::isZoomNotReported(*vehicle());
}

QString CoverageCheck::cameraText() const
{
    QString direction;
    switch (cameraDirection()) {
    case FlightNotes::NotConfirmed:
        return tr("The camera direction is not known.");
    case FlightNotes::FromLog:
        direction = tr("camera angles from the log");
        break;
    case FlightNotes::StraightDown:
        direction = tr("camera straight down, as stated by the operator");
        break;
    case FlightNotes::FixedDown:
        direction = tr("camera fixed to the drone and facing down, as stated by the operator");
        break;
    }
    const QString angle = m_camera.fovFromLog && fovInLog()
        ? tr("horizontal view angle from the log")
        : tr("horizontal view angle %1°").arg(numberText(m_camera.horizontalFovDeg));
    const QString size = tr("%1 x %2").arg(QString::number(usedSize().width()), QString::number(usedSize().height()));
    QStringList text;
    if (filming() == FlightNotes::WholeFlight) {
        text += tr("Video %1, %2, %3.").arg(size, angle, direction);
        text += tr("The camera is considered on for the whole flight.");
    } else if (filming() == FlightNotes::OnlyVideo) {
        text += tr("Video %1, %2, %3.").arg(size, angle, direction);
        text += tr("Only the time with a video counts, %1 of the flight.").arg(lengthText(rangesOf(m_videoSpans)));
    } else if (filming() == FlightNotes::OnlyWatched) {
        text += tr("Video %1, %2, %3.").arg(size, angle, direction);
        text += tr("Only the watched part of the video counts, %1 of %2.")
                    .arg(lengthText(rangesOf(m_watchedSpans)), lengthText(rangesOf(m_videoSpans)));
    } else {
        text += tr("Only the photos count: %1. Photo %2, %3, %4.")
                    .arg(QString::number(photoCount()), size, angle, direction);
    }
    if (isHeadingCourse())
        text += tr("The recording has no heading, the direction of flight is used instead.");
    if (isZoomNotReported())
        text += tr("The camera was zoomed, but its view angle after that is not known: the filmed area may be wrong.");
    if (photosWithoutAngle() > 0)
        text += tr("Photos without a camera angle, not counted: %1.").arg(photosWithoutAngle());
    QStringList added;
    for (const AddedFlights::Flight &flight : m_added.flights()) {
        if (flight.state == AddedFlights::Counted)
            added += tr("%1 of %2").arg(flight.name(), flight.startText());
    }
    if (!added.isEmpty())
        text += tr("Counted together with other flights: %1.").arg(added.join(QStringLiteral("; ")));
    return text.join(QLatin1Char(' '));
}

void CoverageCheck::setHorizontalFovDeg(double fovDeg)
{
    // Settings may come from a damaged file.
    fovDeg = std::isnan(fovDeg) ? 70 : std::clamp(fovDeg, 1.0, 170.0);
    if (m_camera.horizontalFovDeg == fovDeg)
        return;
    m_camera.horizontalFovDeg = fovDeg;
    emit cameraChanged();
    requestUpdate();
}

void CoverageCheck::setFovFromLog(bool fromLog)
{
    if (m_camera.fovFromLog == fromLog)
        return;
    m_camera.fovFromLog = fromLog;
    emit cameraChanged();
    requestUpdate();
}

void CoverageCheck::setImageWidthPx(int widthPx)
{
    widthPx = std::clamp(widthPx, 16, 20'000);
    if (m_camera.imageWidthPx == widthPx)
        return;
    m_camera.imageWidthPx = widthPx;
    emit cameraChanged();
    requestUpdate();
}

void CoverageCheck::setImageHeightPx(int heightPx)
{
    heightPx = std::clamp(heightPx, 16, 20'000);
    if (m_camera.imageHeightPx == heightPx)
        return;
    m_camera.imageHeightPx = heightPx;
    emit cameraChanged();
    requestUpdate();
}

void CoverageCheck::setVideoSize(const QSize &size)
{
    if (m_videoSize == size)
        return;
    m_videoSize = size;
    emit cameraChanged();
    requestUpdate();
}

void CoverageCheck::setVideoSpans(const QList<TimelineSpan> &spans)
{
    if (m_videoSpans == spans)
        return;
    const bool grown = isLonger(m_videoSpans, spans);
    m_videoSpans = spans;
    emit videoSpansChanged();
    if (grown) {
        grow();
        return;
    }
    emit filmingChanged();
    requestUpdate();
}

void CoverageCheck::setWatchedSpans(const QList<TimelineSpan> &spans)
{
    if (m_watchedSpans == spans)
        return;
    const bool grown = spans.size() >= m_watchedSpans.size();
    m_watchedSpans = spans;
    emit watchedSpansChanged();
    if (filming() != FlightNotes::OnlyWatched)
        return;
    // It grows every few seconds, and the numbers stay on the screen meanwhile.
    if (grown)
        grow();
    else
        requestUpdate();
}

std::vector<TimeRange> CoverageCheck::rangesOf(const QList<TimelineSpan> &spans) const
{
    std::vector<TimeRange> ranges;
    if (!vehicle())
        return ranges;
    for (const TimelineSpan &span : spans)
        ranges.push_back({m_notes->flight()->timestampAt(span.startS), m_notes->flight()->timestampAt(span.endS)});
    return ranges;
}

CameraSettings CoverageCheck::camera() const
{
    CameraSettings camera = m_camera;
    camera.mount = mountOf(cameraDirection());
    camera.onlyPhotos = filming() == FlightNotes::OnlyPhotos;
    if (filming() == FlightNotes::OnlyVideo)
        camera.recorded = rangesOf(m_videoSpans);
    else if (filming() == FlightNotes::OnlyWatched)
        camera.recorded = rangesOf(m_watchedSpans);
    if (!m_videoSize.isEmpty() && !camera.onlyPhotos) {
        camera.imageWidthPx = m_videoSize.width();
        camera.imageHeightPx = m_videoSize.height();
    }
    return camera;
}

QSize CoverageCheck::usedSize() const
{
    const CameraSettings used = camera();
    return {used.imageWidthPx, used.imageHeightPx};
}

void CoverageCheck::setRequiredCmPerPixel(double cmPerPixel)
{
    cmPerPixel = std::isnan(cmPerPixel) ? 5 : std::clamp(cmPerPixel, 0.1, 100.0);
    if (m_requiredCmPerPixel == cmPerPixel)
        return;
    m_requiredCmPerPixel = cmPerPixel;
    emit requiredCmPerPixelChanged();
    // The cells keep their detail, only the colors change.
    showGrid();
    updatePlace();
}

void CoverageCheck::setElevationFolder(const QString &folder)
{
    if (m_elevationFolder == folder)
        return;
    m_elevationFolder = folder;
    emit elevationFolderChanged();
    resetGround();
}

// Forgets the ground of another flight or folder.
void CoverageCheck::resetGround()
{
    m_groundReader.cancel();
    m_groundReadAt.reset();
    m_groundPending = false;
    m_ground = std::make_shared<const Ground>();
    m_missingElevationFile.clear();
    m_groundLoading = false;
    m_groundNotLoaded = false;
    giveGroundToFlight();
    emit groundChanged();
    if (!m_elevationFolder.isEmpty() && vehicle() && !vehicle()->positions.samples().empty()) {
        m_groundPending = true;
        requestGround();
    }
    requestUpdate();
}

void CoverageCheck::requestGround()
{
    const VehicleData &data = *vehicle();
    const LocalFrame frame = frameOf(data);
    GroundRequest request{.folder = m_elevationFolder, .frame = frame, .takeoff = takeoffPlace(data)};
    const auto include = [&request, &frame](const VehicleData &flight) {
        for (const PositionSample &position : flight.positions.samples()) {
            const GroundPoint point = frame.toGround({position.latitudeDeg, position.longitudeDeg});
            request.southWest = {std::min(request.southWest.eastM, point.eastM),
                                 std::min(request.southWest.northM, point.northM)};
            request.northEast = {std::max(request.northEast.eastM, point.eastM),
                                 std::max(request.northEast.northM, point.northM)};
        }
    };
    include(data);
    for (const AddedFlights::Flight &flight : m_added.flights()) {
        if (flight.vehicle() && isNear(*flight.vehicle(), data))
            include(*flight.vehicle());
    }
    request.homeAboveSeaM = homeAboveSeaM(data);
    m_groundReadAt = m_notes->flight()->latestCoordinate();
    m_groundReader.request(request);
}

void CoverageCheck::takeGround(const GroundResult &result)
{
    // A drone that flies on needs more ground. Until it comes, the old one is better than none.
    if (m_ground->isFlat() || !result.ground->isFlat())
        m_ground = result.ground;
    m_missingElevationFile = result.missingFile;
    m_groundLoading = result.loading;
    m_groundNotLoaded = result.notLoaded;
    m_groundPending = false;
    giveGroundToFlight();
    emit groundChanged();
    requestUpdate();
}

// For the height above the ground in the readings and events.
void CoverageCheck::giveGroundToFlight()
{
    if (!vehicle())
        return;
    m_notes->flight()->setGround(m_ground->isFlat() ? GroundMap{} : GroundMap{m_ground, frameOf(*vehicle())});
}

void CoverageCheck::requestUpdate()
{
    if (m_updatePending)
        return;
    m_growing = false;
    m_updatePending = true;
    emit busyChanged();
    QMetaObject::invokeMethod(this, &CoverageCheck::update, Qt::QueuedConnection);
}

void CoverageCheck::update()
{
    m_updatePending = false;
    m_grown = false;
    // It starts again as soon as the ground is known.
    if (m_groundPending)
        return;
    std::vector<CameraTrack> tracks(1);
    std::vector<CameraTrack> videoTracks;
    m_counted.assign(1, {});
    if (vehicle() && cameraDirection() != FlightNotes::NotConfirmed) {
        tracks.front() = cameraTrackOf(*vehicle(), camera(), *m_ground);
        if (!m_videoSpans.isEmpty()) {
            CameraSettings video = videoCamera();
            video.onlyPhotos = false;
            video.recorded = rangesOf(m_videoSpans);
            videoTracks.push_back(cameraTrackOf(*vehicle(), video, *m_ground));
        }
    }
    m_videoTracks = std::make_shared<const std::vector<CameraTrack>>(std::move(videoTracks));
    addTracks(tracks);
    m_tracks = std::make_shared<const std::vector<CameraTrack>>(std::move(tracks));
    showAdded();
    updateFrame();
    updatePlace();

    if (m_running)
        m_outdated = true;
    else
        startWorker();
    emit busyChanged();
}

// Also finds out which of the added flights cannot be counted and why.
void CoverageCheck::addTracks(std::vector<CameraTrack> &tracks)
{
    if (!vehicle())
        return;
    const auto openDirection = cameraDirection();
    QStringList ids{m_notes->flight()->flightId()};
    for (AddedFlights::Flight &flight : m_added.flights()) {
        if (flight.state == AddedFlights::Reading || flight.state == AddedFlights::Unreadable)
            continue;
        const VehicleData &data = *flight.vehicle();
        auto direction = flight.camera.direction;
        if (direction == FlightNotes::NotConfirmed) {
            // Usually it is the same drone with the same camera.
            direction = !data.cameraAngles.samples().empty() ? FlightNotes::FromLog
                : openDirection != FlightNotes::FromLog      ? openDirection
                                                             : FlightNotes::NotConfirmed;
        }
        // A live flight begins without a position.
        const bool positionKnown = !vehicle()->positions.samples().empty();
        flight.state = ids.contains(flight.log->id)     ? AddedFlights::SameFlight
            : data.positions.samples().empty()          ? AddedFlights::NoCoordinates
            : direction == FlightNotes::NotConfirmed    ? AddedFlights::NoCameraAngles
            : positionKnown && !isNear(data, *vehicle()) ? AddedFlights::TooFar
                                                        : AddedFlights::Counted;
        ids.append(flight.log->id);
        if (flight.state != AddedFlights::Counted || !positionKnown || openDirection == FlightNotes::NotConfirmed)
            continue;

        CameraSettings camera = this->camera();
        camera.mount = mountOf(direction);
        camera.recorded.reset();
        const std::vector<TimeRange> recorded = rangesOfVideos(flight.camera.videos, data.timeRange()->startUs);
        if (flight.camera.filming == FlightNotes::OnlyVideo && !recorded.empty())
            camera.recorded = recorded;
        else if (flight.camera.filming == FlightNotes::OnlyWatched)
            camera.recorded = watchedRanges(flight.camera, data.timeRange()->startUs);
        camera.onlyPhotos = !camera.recorded && !data.photos.samples().empty()
            && flight.camera.filming != FlightNotes::WholeFlight;
        TrackOrigin origin{.frame = tracks.front().frame};
        if (!m_ground->isFlat()) {
            const auto takeoff = takeoffPlace(data);
            origin.takeoffHeightM = takeoff ? m_ground->heightM(origin.frame.toGround(*takeoff))
                                            : homeAboveSeaM(data) - homeAboveSeaM(*vehicle());
        }
        tracks.push_back(cameraTrackOf(data, camera, *m_ground, origin));
        m_counted.push_back({.name = flight.name(), .startUs = data.timeRange()->startUs});
    }
}

void CoverageCheck::startWorker()
{
    m_outdated = false;
    m_sinceStart.start();
    std::vector<GroundPoint> site;
    if (m_notes) {
        for (const QGeoCoordinate &corner : m_notes->site())
            site.push_back(groundPointOf(localFrame(), corner));
    }
    // A site is there before the drone has filmed anything of it, so all of it is still missing.
    const bool siteIsMissing = !site.empty() && vehicle() && !vehicle()->positions.samples().empty()
        && cameraDirection() != FlightNotes::NotConfirmed;
    const auto isEmpty = [](const CameraTrack &track) { return track.views.empty(); };
    if (!siteIsMissing && std::ranges::all_of(*m_tracks, isEmpty) && std::ranges::all_of(*m_videoTracks, isEmpty)) {
        m_grid = {};
        m_videoZone = {};
        m_notWatchedM2 = 0;
        showGrid();
        return;
    }

    m_running = true;
    struct Grids {
        CoverageGrid counted;
        CoverageGrid video;
    };
    auto promise = std::make_shared<QPromise<Grids>>();
    promise->future().then(this, [this](QFuture<Grids> result) {
        m_running = false;
        m_lastDurationMs = m_sinceStart.elapsed();
        m_sinceFinish.start();
        // A waiting update starts the worker again by itself.
        if (m_outdated && !m_updatePending) {
            startWorker();
        } else if (!m_updatePending) {
            Grids grids = result.takeResult();
            m_grid = std::move(grids.counted);
            // When the whole flight counts, all of it has a color, and the zone has to stand out.
            const CoverageGrid clear = filming() == FlightNotes::WholeFlight ? CoverageGrid{} : m_grid;
            m_videoZone = grids.video.cmPerPixel.empty() ? CoverageImage{}
                                                         : placed(grids.video, zoneImageOf(grids.video, clear));
            m_notWatchedM2 = filming() == FlightNotes::OnlyWatched ? areaOutsideM2(grids.video, m_grid) : 0;
            showGrid();
        }
        emit busyChanged();
        if (!m_running && std::exchange(m_grown, false))
            grow();
    });
    QThreadPool::globalInstance()->start([promise, tracks = m_tracks, videoTracks = m_videoTracks, ground = m_ground,
                                          site = std::move(site)] {
        promise->start();
        std::vector<CameraView> views;
        for (const CameraTrack &track : *tracks)
            views.insert(views.end(), track.views.begin(), track.views.end());
        Grids grids;
        if (!views.empty() || !site.empty())
            grids.counted = coverageOf(views, site, *ground);
        for (const CameraTrack &track : *videoTracks)
            grids.video = coverageOf(track.views, {}, *ground);
        promise->addResult(std::move(grids));
        promise->finish();
    });
}

CoverageImage CoverageCheck::placed(const CoverageGrid &grid, const QImage &image) const
{
    const LocalFrame &frame = localFrame();
    const GroundPoint &corner = grid.northWest;
    const QGeoCoordinate northWest = coordinateOf(frame.toGeo(corner));
    const QGeoCoordinate northEast =
        coordinateOf(frame.toGeo({corner.eastM + grid.columns * grid.cellM, corner.northM}));
    return {.image = image,
            .northWest = northWest,
            .longitudeSpanDeg = std::remainder(northEast.longitude() - northWest.longitude(), 360.0)};
}

void CoverageCheck::showGrid()
{
    const bool hasSite = m_notes && !m_notes->site().isEmpty();
    m_summary = summaryOf(m_grid, m_requiredCmPerPixel);
    m_coverage = {};
    m_gaps.clear();
    if (isAvailable())
        m_coverage = placed(m_grid, imageOf(m_grid, m_requiredCmPerPixel, hasSite));
    // Without a site nobody said what had to be filmed, so there is nothing to miss.
    if (hasSite) {
        for (const CoverageGap &gap : m_summary.gaps)
            m_gaps.append({.areaM2 = gap.areaM2, .coordinate = coordinateOf(localFrame().toGeo(gap.center))});
    }
    emit coverageChanged();
}

std::optional<QList<QGeoCoordinate>> CoverageCheck::routeOverGaps(double stripM, std::size_t maxStrips) const
{
    QList<QGeoCoordinate> route;
    // Without a site the summary has gaps too, but nobody asked to film there.
    if (m_gaps.isEmpty())
        return route;
    const auto points = routeOver(m_grid, m_summary.gaps, stripM, {}, maxStrips);
    if (!points)
        return std::nullopt;
    for (const GroundPoint &point : *points)
        route.append(coordinateOf(localFrame().toGeo(point)));
    return route;
}

void CoverageCheck::updateFrame()
{
    QList<QGeoCoordinate> corners;
    if (vehicle() && cameraDirection() != FlightNotes::NotConfirmed) {
        const FlightReplay &flight = *m_notes->flight();
        const LocalFrame frame = flightFrame(); // the calculation may still wait for the heights of the ground
        const auto view = viewAt(*vehicle(), camera(), frame, flight.timestampAt(flight.positionS()),
                                 *m_ground);
        if (view) {
            for (const GroundPoint &corner : footprintOf(*view, *m_ground))
                corners.append(coordinateOf(frame.toGeo(corner)));
        }
    }
    updatePicturePlace();
    if (corners.isEmpty() && m_frame.isEmpty())
        return;
    m_frame = corners;
    emit frameChanged();
}

CameraSettings CoverageCheck::videoCamera() const
{
    CameraSettings video = camera();
    if (!m_videoSize.isEmpty()) {
        video.imageWidthPx = m_videoSize.width();
        video.imageHeightPx = m_videoSize.height();
    }
    return video;
}

std::vector<PicturePose> CoverageCheck::picturePoses(const TimeRange &range, double stepM, bool onlySite) const
{
    if (!vehicle() || m_videoSize.isEmpty())
        return {};
    const LocalFrame frame = frameOf(*vehicle());
    PictureSeries series{.range = range, .stepM = stepM};
    if (onlySite) {
        for (const QGeoCoordinate &corner : m_notes->site())
            series.site.push_back(groundPointOf(frame, corner));
    }
    return posesOf(*vehicle(), videoCamera(), frame, series, *m_ground);
}

std::optional<PicturePose> CoverageCheck::picturePoseAt(std::int64_t timestampUs) const
{
    return vehicle() ? poseAt(*vehicle(), videoCamera(), timestampUs) : std::nullopt;
}

std::optional<double> CoverageCheck::usualPictureStepM(const TimeRange &range) const
{
    return vehicle() && !m_videoSize.isEmpty() ? usualStepM(*vehicle(), videoCamera(), range) : std::nullopt;
}

std::optional<CameraView> CoverageCheck::videoView() const
{
    if (!vehicle() || m_videoSize.isEmpty() || cameraDirection() == FlightNotes::NotConfirmed)
        return std::nullopt;
    const FlightReplay &flight = *m_notes->flight();
    return viewAt(*vehicle(), videoCamera(), flightFrame(), flight.timestampAt(flight.positionS()), *m_ground);
}

std::optional<CameraView> CoverageCheck::videoViewAt(std::int64_t timestampUs) const
{
    if (!vehicle() || m_videoSize.isEmpty() || cameraDirection() == FlightNotes::NotConfirmed)
        return std::nullopt;
    return viewAt(*vehicle(), videoCamera(), flightFrame(), timestampUs, *m_ground);
}

QGeoCoordinate CoverageCheck::coordinateAt(const QPointF &picturePlace) const
{
    const auto view = videoView();
    const auto place = view ? groundOf(*view, {picturePlace.x(), picturePlace.y()}, *m_ground) : std::nullopt;
    return place ? coordinateOf(flightFrame().toGeo(*place)) : QGeoCoordinate();
}

void CoverageCheck::updatePicturePlace()
{
    std::optional<QPointF> point;
    if (m_place.coordinate.isValid()) {
        const auto view = videoView();
        const auto seen =
            view ? pictureOf(*view, groundPointOf(flightFrame(), m_place.coordinate), *m_ground) : std::nullopt;
        if (seen)
            point = QPointF(seen->right, seen->down);
    }
    if (m_picturePlace == point)
        return;
    m_picturePlace = point;
    emit picturePlaceChanged();
}

void CoverageCheck::selectPlace(const QGeoCoordinate &coordinate)
{
    m_place = {.coordinate = coordinate};
    updatePicturePlace();
    if (coordinate.isValid())
        updatePlace();
    else
        emit placeChanged();
}

void CoverageCheck::clearPlace()
{
    selectPlace({});
}

void CoverageCheck::updatePlace()
{
    if (!m_place.coordinate.isValid())
        return;
    m_place.moments.clear();
    m_place.directionCount = 0;
    if (vehicle()) {
        const FlightReplay &flight = *m_notes->flight();
        const PlaceHistory history =
            historyOf(*m_tracks, groundPointOf(localFrame(), m_place.coordinate), m_requiredCmPerPixel, *m_ground);
        for (const PlaceMoment &moment : history.moments) {
            const Counted &counted = m_counted[moment.track];
            const auto secondsAt = [&](std::int64_t timestampUs) {
                return moment.track == 0 ? flight.secondsAt(timestampUs) : double(timestampUs - counted.startUs) / 1e6;
            };
            m_place.moments.append({.startS = secondsAt(moment.range.startUs),
                                    .endS = secondsAt(moment.range.endUs),
                                    .bestS = secondsAt(moment.bestUs),
                                    .cmPerPixel = moment.best.cmPerPixel,
                                    .angleDeg = moment.best.angleDeg,
                                    .detailed = moment.best.cmPerPixel <= m_requiredCmPerPixel,
                                    .flightName = counted.name});
        }
        addVideoMoments(m_place.moments);
        m_place.onlyPhotos = std::ranges::all_of(
            history.moments, [this](const PlaceMoment &moment) { return (*m_tracks)[moment.track].onlyPhotos; });
        m_place.directionCount = history.directionCount;
    }
    emit placeChanged();
}

void CoverageCheck::addVideoMoments(QList<MomentItem> &moments) const
{
    const FlightReplay &flight = *m_notes->flight();
    const PlaceHistory history =
        historyOf(*m_videoTracks, groundPointOf(localFrame(), m_place.coordinate), m_requiredCmPerPixel, *m_ground);
    const std::vector<TimeRange> ranges = rangesOf(m_videoSpans);
    for (MomentItem &moment : moments) {
        if (!moment.flightName.isEmpty())
            continue;
        const auto isOnVideo = [&](const TimeRange &range) { return contains(range, flight.timestampAt(moment.bestS)); };
        if (std::ranges::any_of(ranges, isOnVideo)) {
            moment.onVideo = true;
            moment.videoS = moment.bestS;
            continue;
        }
        // The finest moments come first, so the first one of the same pass is the best one.
        const auto recorded = std::ranges::find_if(history.moments, [&](const PlaceMoment &video) {
            return flight.secondsAt(video.range.startUs) <= moment.endS
                && flight.secondsAt(video.range.endUs) >= moment.startS;
        });
        if (recorded != history.moments.end()) {
            moment.onVideo = true;
            moment.videoS = flight.secondsAt(recorded->bestUs);
        }
    }
}
