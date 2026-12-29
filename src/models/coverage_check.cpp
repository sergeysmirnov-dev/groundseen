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

using namespace groundseen;

namespace {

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

} // namespace

CoverageCheck::CoverageCheck(QObject *parent)
    : QObject(parent), m_track(std::make_shared<const CameraTrack>()), m_ground(std::make_shared<const Ground>())
{
    connect(&m_groundReader, &GroundReader::finished, this, &CoverageCheck::takeGround);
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
            m_grid = {};
            showGrid();
            emit flightChanged();
            resetGround();
        });
        connect(m_notes, &FlightNotes::siteChanged, this, &CoverageCheck::requestUpdate);
        connect(m_notes, &FlightNotes::cameraDirectionChanged, this, &CoverageCheck::requestUpdate);
        connect(m_notes, &FlightNotes::cameraDirectionChanged, this, &CoverageCheck::directionChanged);
        connect(m_notes, &FlightNotes::filmingChanged, this, &CoverageCheck::requestUpdate);
        connect(m_notes, &FlightNotes::filmingChanged, this, &CoverageCheck::filmingChanged);
        connect(m_notes, &FlightNotes::flightChanged, this, &CoverageCheck::followFlight);
        followFlight();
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

// Calculates a live flight again and again, with a rest that depends on how long it takes.
void CoverageCheck::followData()
{
    constexpr qint64 minRestMs = 2'000;
    constexpr double maxMoveM = 1'000; // half of what is read around the track
    if (!m_notes->flight()->isLive())
        return;
    // The first camera angles and photos may arrive long after the first packet.
    emit flightChanged();
    emit directionChanged();
    emit filmingChanged();
    const QGeoCoordinate latest = m_notes->flight()->latestCoordinate();
    if (!m_elevationFolder.isEmpty() && latest.isValid()
        && (!m_groundReadAt || m_groundReadAt->distanceTo(latest) > maxMoveM)) {
        requestGround();
    }
    if (m_updatePending || m_running
        || (m_sinceFinish.isValid() && m_sinceFinish.elapsed() < std::max(minRestMs, 2 * m_lastDurationMs)))
        return;
    m_growing = true;
    update();
}

const VehicleData *CoverageCheck::vehicle() const
{
    return m_notes && m_notes->flight() ? m_notes->flight()->vehicle() : nullptr;
}

bool CoverageCheck::anglesInLog() const
{
    return vehicle() && !vehicle()->cameraAngles.samples().empty();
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
    const bool wholeFlight = photoCount() == 0 || (m_notes && m_notes->filming() == FlightNotes::WholeFlight);
    return wholeFlight ? FlightNotes::WholeFlight : FlightNotes::OnlyPhotos;
}

double CoverageCheck::currentFovDeg() const
{
    return m_camera.fovFromLog && fovInLog() ? vehicle()->cameraFovs.samples().back().horizontalDeg
                                             : m_camera.horizontalFovDeg;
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
    const QString size =
        tr("%1 x %2").arg(QString::number(m_camera.imageWidthPx), QString::number(m_camera.imageHeightPx));
    if (filming() == FlightNotes::WholeFlight) {
        return tr("Video %1, %2, %3.").arg(size, angle, direction) + QLatin1Char(' ')
            + tr("The camera is considered on for the whole flight.");
    }
    QString text = tr("Only the photos count: %1. Photo %2, %3, %4.")
                       .arg(QString::number(photoCount()), size, angle, direction);
    if (photosWithoutAngle() > 0)
        text += QLatin1Char(' ') + tr("Photos without a camera angle, not counted: %1.").arg(photosWithoutAngle());
    return text;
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
    for (const PositionSample &position : data.positions.samples()) {
        const GroundPoint point = frame.toGround({position.latitudeDeg, position.longitudeDeg});
        request.southWest = {std::min(request.southWest.eastM, point.eastM),
                             std::min(request.southWest.northM, point.northM)};
        request.northEast = {std::max(request.northEast.eastM, point.eastM),
                             std::max(request.northEast.northM, point.northM)};
    }
    if (!data.motion.samples().empty()) {
        const MotionSample &motion = data.motion.samples().front();
        request.homeAboveSeaM = motion.altitudeAboveSeaM - motion.altitudeAboveHomeM;
    }
    m_groundReadAt = m_notes->flight()->latestCoordinate();
    m_groundReader.request(request);
}

void CoverageCheck::takeGround(const GroundResult &result)
{
    m_ground = result.ground;
    m_missingElevationFile = result.missingFile;
    m_groundPending = false;
    emit groundChanged();
    requestUpdate();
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
    // It starts again as soon as the ground is known.
    if (m_groundPending)
        return;
    CameraTrack track;
    const auto direction = cameraDirection();
    m_camera.mount = direction == FlightNotes::FixedDown ? CameraMount::FixedDown
        : direction == FlightNotes::StraightDown         ? CameraMount::StraightDown
                                                         : CameraMount::Gimbal;
    m_camera.onlyPhotos = filming() == FlightNotes::OnlyPhotos;
    if (vehicle() && direction != FlightNotes::NotConfirmed)
        track = cameraTrackOf(*vehicle(), m_camera, *m_ground);
    m_track = std::make_shared<const CameraTrack>(std::move(track));
    updateFrame();
    updatePlace();

    if (m_running)
        m_outdated = true;
    else
        startWorker();
    emit busyChanged();
}

void CoverageCheck::startWorker()
{
    m_outdated = false;
    m_sinceStart.start();
    std::vector<GroundPoint> site;
    if (m_notes) {
        for (const QGeoCoordinate &corner : m_notes->site())
            site.push_back(groundPointOf(m_track->frame, corner));
    }
    if (m_track->views.empty()) {
        m_grid = {};
        showGrid();
        return;
    }

    m_running = true;
    auto promise = std::make_shared<QPromise<CoverageGrid>>();
    promise->future().then(this, [this](QFuture<CoverageGrid> result) {
        m_running = false;
        m_lastDurationMs = m_sinceStart.elapsed();
        m_sinceFinish.start();
        // A waiting update starts the worker again by itself.
        if (m_outdated && !m_updatePending) {
            startWorker();
        } else if (!m_updatePending) {
            m_grid = result.takeResult();
            showGrid();
        }
        emit busyChanged();
    });
    QThreadPool::globalInstance()->start([promise, track = m_track, ground = m_ground, site = std::move(site)] {
        promise->start();
        promise->addResult(coverageOf(track->views, site, *ground));
        promise->finish();
    });
}

void CoverageCheck::showGrid()
{
    const bool hasSite = m_notes && !m_notes->site().isEmpty();
    m_summary = summaryOf(m_grid, m_requiredCmPerPixel);
    m_coverage = {};
    m_gaps.clear();
    if (isAvailable()) {
        const LocalFrame &frame = m_track->frame;
        const GroundPoint &corner = m_grid.northWest;
        const double widthM = m_grid.columns * m_grid.cellM;
        const QGeoCoordinate northWest = coordinateOf(frame.toGeo(corner));
        const QGeoCoordinate northEast = coordinateOf(frame.toGeo({corner.eastM + widthM, corner.northM}));
        m_coverage = {.image = imageOf(m_grid, m_requiredCmPerPixel, hasSite),
                      .northWest = northWest,
                      .longitudeSpanDeg =
                          std::remainder(northEast.longitude() - northWest.longitude(), 360.0)};
    }
    // Without a site nobody said what had to be filmed, so there is nothing to miss.
    if (hasSite) {
        for (const CoverageGap &gap : m_summary.gaps)
            m_gaps.append({.areaM2 = gap.areaM2, .coordinate = coordinateOf(m_track->frame.toGeo(gap.center))});
    }
    emit coverageChanged();
}

QList<QGeoCoordinate> CoverageCheck::routeOverGaps(double stripM) const
{
    QList<QGeoCoordinate> route;
    // Without a site the summary has gaps too, but nobody asked to film there.
    if (m_gaps.isEmpty())
        return route;
    for (const GroundPoint &point : routeOver(m_grid, m_summary.gaps, stripM, {}))
        route.append(coordinateOf(m_track->frame.toGeo(point)));
    return route;
}

void CoverageCheck::updateFrame()
{
    QList<QGeoCoordinate> corners;
    if (vehicle() && cameraDirection() != FlightNotes::NotConfirmed) {
        const FlightReplay &flight = *m_notes->flight();
        const auto view = viewAt(*vehicle(), m_camera, m_track->frame, flight.timestampAt(flight.positionS()),
                                 *m_ground);
        if (view) {
            for (const GroundPoint &corner : footprintOf(*view, *m_ground))
                corners.append(coordinateOf(m_track->frame.toGeo(corner)));
        }
    }
    if (corners.isEmpty() && m_frame.isEmpty())
        return;
    m_frame = corners;
    emit frameChanged();
}

void CoverageCheck::selectPlace(const QGeoCoordinate &coordinate)
{
    m_place = {.coordinate = coordinate};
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
            historyOf(*m_track, groundPointOf(m_track->frame, m_place.coordinate), m_requiredCmPerPixel, *m_ground);
        for (const PlaceMoment &moment : history.moments) {
            m_place.moments.append({.startS = flight.secondsAt(moment.range.startUs),
                                    .endS = flight.secondsAt(moment.range.endUs),
                                    .bestS = flight.secondsAt(moment.bestUs),
                                    .cmPerPixel = moment.best.cmPerPixel,
                                    .angleDeg = moment.best.angleDeg,
                                    .detailed = moment.best.cmPerPixel <= m_requiredCmPerPixel});
        }
        m_place.directionCount = history.directionCount;
    }
    emit placeChanged();
}
