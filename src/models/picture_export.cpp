// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/picture_export.h"

#include "models/photo_tags.h"
#include "video/video_file.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPromise>
#include <QSaveFile>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <memory>

using namespace groundseen;

namespace {

// Returns an empty string or the reason of a failure.
QString savePicture(const QString &path, const QImage &picture, const std::optional<PicturePose> &pose)
{
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!picture.save(&buffer, "jpg", 95))
        return PictureExport::tr("This picture cannot be saved as JPEG.");
    if (pose) {
        jpeg = withTags(jpeg, {.takenUs = pose->timestampUs,
                               .size = picture.size(),
                               .horizontalFovDeg = pose->horizontalFovDeg,
                               .latitudeDeg = pose->place.latitudeDeg,
                               .longitudeDeg = pose->place.longitudeDeg,
                               .heightAboveSeaM = pose->heightAboveSeaM,
                               .directionDeg = pose->directionDeg});
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(jpeg) != jpeg.size() || !file.commit())
        return file.errorString();
    return {};
}

// Nothing that is already on the disk is overwritten.
QString makeFolder(const QString &parent, const QString &name)
{
    const QDir folder(parent);
    for (int number = 1; number < 1000; ++number) {
        const QString tried = number == 1 ? name : QStringLiteral("%1 (%2)").arg(name).arg(number);
        if (!folder.exists(tried))
            return folder.mkdir(tried) ? folder.filePath(tried) : QString();
    }
    return {};
}

} // namespace

PictureExport::PictureExport(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcherBase::finished, this, &PictureExport::finish);
    connect(&m_watcher, &QFutureWatcherBase::progressValueChanged, this, &PictureExport::progressChanged);
}

PictureExport::~PictureExport()
{
    m_watcher.cancel();
}

void PictureExport::setVideo(FlightVideo *video)
{
    if (m_video == video)
        return;
    m_video = video;
    emit changed();
}

void PictureExport::setCoverage(CoverageCheck *coverage)
{
    if (m_coverage == coverage)
        return;
    m_coverage = coverage;
    emit changed();
}

void PictureExport::setStepM(double stepM)
{
    stepM = std::isfinite(stepM) ? std::clamp(stepM, 0.5, 10'000.0) : 10;
    if (m_stepM == stepM)
        return;
    m_stepM = stepM;
    update();
}

void PictureExport::setOnlySite(bool onlySite)
{
    if (m_onlySite == onlySite)
        return;
    m_onlySite = onlySite;
    update();
}

bool PictureExport::isReady() const
{
    return m_video && m_video->player() && m_video->player()->isLoaded() && m_coverage && m_coverage->notes()
        && m_coverage->notes()->flight() && m_coverage->notes()->flight()->isLoaded();
}

std::optional<TimeRange> PictureExport::videoRange() const
{
    if (!isReady())
        return std::nullopt;
    const FlightReplay &flight = *m_coverage->notes()->flight();
    const double startS = std::max(m_video->startS(), 0.0);
    const double endS = std::min(m_video->endS(), flight.durationS());
    if (startS >= endS)
        return std::nullopt;
    return TimeRange{.startUs = flight.timestampAt(startS), .endUs = flight.timestampAt(endS)};
}

void PictureExport::prepare()
{
    const auto range = videoRange();
    m_onlySite = range && !m_coverage->notes()->site().isEmpty();
    if (const auto stepM = range ? m_coverage->usualPictureStepM(*range) : std::nullopt)
        m_stepM = std::clamp(std::round(*stepM), 1.0, 1000.0);
    if (!m_running)
        m_resultText.clear();
    emit runningChanged();
    update();
}

void PictureExport::update()
{
    const auto range = videoRange();
    m_poses = range ? m_coverage->picturePoses(*range, m_stepM, m_onlySite) : std::vector<PicturePose>();
    emit changed();
}

QString PictureExport::suggestedName() const
{
    if (!isReady())
        return {};
    const double timeS = std::max(m_video->player()->pictureTimeS(), 0.0);
    const QTime time = QTime(0, 0).addMSecs(int(std::llround(timeS * 1000)));
    return QStringLiteral("%1_%2.jpg").arg(QFileInfo(m_video->name()).completeBaseName(),
                                          time.toString(QStringLiteral("HH-mm-ss-zzz")));
}

QString PictureExport::saveShown(const QUrl &file) const
{
    if (!isReady() || !m_video->isAtCursor() || !m_video->player()->picture().isValid())
        return tr("There is no picture for this moment.");
    const VideoPlayer &player = *m_video->player();
    const FlightReplay &flight = *m_coverage->notes()->flight();
    return savePicture(file.toLocalFile(), player.picture().toImage(),
                       m_coverage->picturePoseAt(flight.timestampAt(m_video->startS() + player.pictureTimeS())));
}

void PictureExport::start(const QUrl &parentFolder)
{
    if (m_running || !isReady() || m_poses.empty())
        return;
    m_running = true;
    m_resultText.clear();
    m_folder.clear();
    emit runningChanged();

    const std::int64_t videoStartUs = m_coverage->notes()->flight()->timestampAt(m_video->startS());
    const QString base = QFileInfo(m_video->name()).completeBaseName();
    auto promise = std::make_shared<QPromise<Result>>();
    m_watcher.setFuture(promise->future());
    QThreadPool::globalInstance()->start([promise, videoStartUs, base, poses = m_poses,
                                          path = m_video->player()->source().toLocalFile(),
                                          index = m_video->player()->index(), parent = parentFolder.toLocalFile()] {
        promise->start();
        promise->setProgressRange(0, int(poses.size()));
        Result result;
        video::VideoFile file(path, index);
        result.error = file.errorText();
        if (result.error.isEmpty()) {
            result.folder = makeFolder(parent, base + QStringLiteral("_pictures"));
            if (result.folder.isEmpty())
                result.error = tr("Cannot create a folder there.");
        }
        for (std::size_t i = 0; i < poses.size() && result.error.isEmpty() && !promise->isCanceled(); ++i) {
            // Half a picture of time makes no difference: the clocks are not that exact.
            const auto picture = file.pictureAt(poses[i].timestampUs - videoStartUs);
            if (!picture) {
                result.error = tr("The video is damaged.");
                break;
            }
            const QString name = QStringLiteral("%1_%2.jpg").arg(base).arg(i + 1, 5, 10, QLatin1Char('0'));
            result.error = savePicture(result.folder + QLatin1Char('/') + name, picture->frame.toImage(), poses[i]);
            if (result.error.isEmpty())
                ++result.savedCount;
            promise->setProgressValue(int(i + 1));
        }
        promise->addResult(std::move(result));
        promise->finish();
    });
}

void PictureExport::stop()
{
    m_watcher.cancel();
}

double PictureExport::progress() const
{
    return m_watcher.progressMaximum() > 0 ? double(m_watcher.progressValue()) / m_watcher.progressMaximum() : 0;
}

void PictureExport::finish()
{
    m_running = false;
    if (m_watcher.future().resultCount() > 0) {
        const Result result = m_watcher.result();
        if (result.savedCount > 0)
            m_folder = QUrl::fromLocalFile(result.folder);
        m_resultText = tr("Pictures saved: %1.").arg(result.savedCount);
        if (!result.error.isEmpty())
            m_resultText += ' ' + result.error;
    } else {
        m_resultText = tr("Stopped. Pictures that were ready stay in the folder.");
    }
    emit runningChanged();
}
