// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/hint_search.h"

#include "hints/camera_path.h"
#include "hints/look_times.h"
#include "hints/person_finder.h"
#include "hints/person_size.h"
#include "models/json_file.h"
#include "video/video_file.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QPromise>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <utility>

using namespace groundseen;

namespace {

// The frame of a finding moves with the ground for this long before and after the picture.
constexpr std::int64_t kMarkUs = 1'000'000;
// So many pictures are searched at once while the camera films. Then the newest ones come first again.
constexpr std::size_t kLivePart = 3;
// Without telemetry the ground is followed only roughly.
constexpr std::int64_t kRoughMarkUs = 500'000;
// On the picture of a camera a finding is always late, so older pictures are needed too.
constexpr std::int64_t kLiveLooksUs = 12'000'000;
// Between two pictures of one person this close the frame moves evenly.
constexpr std::int64_t kMarkPauseUs = 3'000'000;
// Measured on open pictures: below this size there is nothing to rely on.
constexpr double kSmallestPersonPx = 20;

PicturePlace centerOf(const PictureBox &box)
{
    return {(box.left + box.right) / 2, (box.top + box.bottom) / 2};
}

PicturePlace feetOf(const PictureBox &box)
{
    return {(box.left + box.right) / 2, box.bottom};
}

PictureBox moved(const PictureBox &box, double right, double down)
{
    return {box.left + right, box.top + down, box.right + right, box.bottom + down};
}

PictureBox between(const PictureBox &a, const PictureBox &b, double part)
{
    return {std::lerp(a.left, b.left, part), std::lerp(a.top, b.top, part), std::lerp(a.right, b.right, part),
            std::lerp(a.bottom, b.bottom, part)};
}

PictureData dataOf(const QImage &picture)
{
    return {.rgb = picture.constBits(),
            .widthPx = picture.width(),
            .heightPx = picture.height(),
            .bytesPerLine = picture.bytesPerLine()};
}

QImage rgbPictureAt(video::VideoFile &file, std::int64_t &timeUs)
{
    const auto picture = file.pictureAt(timeUs);
    if (!picture)
        return {};
    timeUs = picture->timeUs;
    return picture->frame.toImage().convertToFormat(QImage::Format_RGB888);
}

// The finding with something around it.
QByteArray cutOut(const QImage &picture, const PictureBox &box)
{
    constexpr int sidePx = 96;
    const double side = std::max({(box.right - box.left) * 2, (box.bottom - box.top) * 2, 64.0});
    const PicturePlace center = centerOf(box);
    const QRect part(int(center.right - side / 2), int(center.down - side / 2), int(side), int(side));
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    picture.copy(part).scaled(sidePx, sidePx, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(&buffer, "jpg", 80);
    return jpeg;
}

QString nameOfModel(const QString &path)
{
    const QFileInfo file(path);
    return QStringLiteral("%1, %2").arg(file.fileName()).arg(file.size());
}

// Next to the notes of the flight.
QString hintsPathOf(const QString &flightId)
{
    const QString path = FlightNotes::filePath(flightId);
    return path.isEmpty() ? QString() : path.chopped(5) + QStringLiteral(".hints.json");
}

// Decoded pictures begin with the brightness of every point.
SmallPicture smallPictureOf(QVideoFrame picture)
{
    const QVideoFrameFormat::PixelFormat format = picture.pixelFormat();
    const bool isPlain = format == QVideoFrameFormat::Format_YUV420P || format == QVideoFrameFormat::Format_YUV422P
        || format == QVideoFrameFormat::Format_NV12;
    if (!isPlain || !picture.map(QVideoFrame::ReadOnly))
        return groundseen::smallPictureOf(dataOf(picture.toImage().convertToFormat(QImage::Format_RGB888)));
    const SmallPicture small =
        groundseen::smallPictureOf(picture.bits(0), picture.width(), picture.height(), picture.bytesPerLine(0));
    picture.unmap();
    return small;
}

} // namespace

// Belongs to one search. Only its worker uses it.
struct HintSearch::Tools {
    std::unique_ptr<PersonFinder> finder;
    // The last picture that has a look, to compare the next one with.
    QString beforePath;
    std::int64_t beforeUs = -1;
    SmallPicture before;
};

int HintSearch::Found::percent() const
{
    return int(std::lround(confidence * 100));
}

HintSearch::HintSearch(QObject *parent) : QObject(parent)
{
    m_writer.setMaxThreadCount(1);
    connect(&m_watcher, &QFutureWatcherBase::resultsReadyAt, this, &HintSearch::takeSteps);
    connect(&m_watcher, &QFutureWatcherBase::finished, this, &HintSearch::finishVideo);
    connect(&m_lookWatcher, &QFutureWatcherBase::finished, this, [this] {
        m_measuring = false;
        m_liveLooks.push_back(m_lookWatcher.result());
        updateMarks();
    });
}

HintSearch::~HintSearch()
{
    m_watcher.disconnect(this);
    m_lookWatcher.disconnect(this);
    m_watcher.cancel();
    finishWriting();
}

bool HintSearch::isAvailable()
{
    return PersonFinder::isAvailable();
}

int HintSearch::lowestPercent()
{
    return int(std::lround(PersonFinder::leastConfidence * 100));
}

void HintSearch::setVideo(FlightVideo *video)
{
    if (m_video == video)
        return;
    if (m_video)
        m_video->disconnect(this);
    m_video = video;
    if (m_video) {
        connect(m_video, &FlightVideo::videoChanged, this, &HintSearch::requestUpdate);
        connect(m_video, &FlightVideo::cursorChanged, this, &HintSearch::updateMarks);
        connect(m_video, &FlightVideo::currentChanged, this, &HintSearch::updateMarks);
        connect(m_video, &FlightVideo::livePicture, this, &HintSearch::followCamera);
    }
    emit sourceChanged();
    requestUpdate();
}

void HintSearch::setCoverage(CoverageCheck *coverage)
{
    if (m_coverage == coverage)
        return;
    if (m_coverage)
        m_coverage->disconnect(this);
    m_coverage = coverage;
    if (m_coverage) {
        // They decide where on the ground a finding is.
        connect(m_coverage, &CoverageCheck::cameraChanged, this, &HintSearch::requestUpdate);
        connect(m_coverage, &CoverageCheck::directionChanged, this, &HintSearch::requestUpdate);
        connect(m_coverage, &CoverageCheck::groundChanged, this, &HintSearch::requestUpdate);
        connect(m_coverage, &CoverageCheck::notesChanged, this, &HintSearch::followNotes);
    }
    emit sourceChanged();
    followNotes();
}

void HintSearch::followNotes()
{
    if (const FlightNotes *notes = m_coverage ? m_coverage->notes() : nullptr) {
        connect(notes, &FlightNotes::reloaded, this, &HintSearch::load, Qt::UniqueConnection);
        connect(notes, &FlightNotes::flightChanged, this, &HintSearch::followFlight, Qt::UniqueConnection);
    }
    followFlight();
}

void HintSearch::followFlight()
{
    if (flight()) {
        connect(flight(), &FlightReplay::positionChanged, this, &HintSearch::updateMarks, Qt::UniqueConnection);
        connect(flight(), &FlightReplay::flightIdChanged, this, &HintSearch::followLiveId, Qt::UniqueConnection);
    }
    load();
}

// The search of a live flight may begin before the flight has its file for notes.
void HintSearch::followLiveId()
{
    const QString path = hintsPathOf(flight()->flightId());
    if (!flight()->isReceived() || path.isEmpty() || path == m_filePath)
        return;
    m_filePath = path;
    m_unsaved = !m_searched.empty();
    if (m_unsaved && !isRunning())
        save();
}

FlightReplay *HintSearch::flight() const
{
    return m_coverage && m_coverage->notes() ? m_coverage->notes()->flight() : nullptr;
}

void HintSearch::setModelPath(const QString &path)
{
    if (m_modelPath == path)
        return;
    stop();
    m_modelPath = path;
    m_errorText.clear();
    emit modelChanged();
    emit progressChanged();
}

void HintSearch::setThorough(bool thorough)
{
    if (m_thorough == thorough)
        return;
    stop();
    m_thorough = thorough;
    emit progressChanged();
}

QString HintSearch::usedModel() const
{
    const QString own = QCoreApplication::applicationDirPath() + QStringLiteral("/models/people.onnx");
    const QString path = m_modelPath.isEmpty() ? own : m_modelPath;
    return QFileInfo(path).isFile() ? path : QString();
}

void HintSearch::setLeastPercent(int percent)
{
    percent = std::clamp(percent, lowestPercent(), 95);
    if (m_leastPercent == percent)
        return;
    m_leastPercent = percent;
    emit leastPercentChanged();
    placeAll();
}

void HintSearch::setShowChecked(bool show)
{
    if (m_showChecked == show)
        return;
    m_showChecked = show;
    emit showCheckedChanged();
    showHints();
}

// The video may begin before the flight.
std::int64_t HintSearch::videoStartUs(const FlightVideo::Ready &video) const
{
    return flight()->timestampAt(0) + std::llround(video.startS * 1e6);
}

bool HintSearch::isSame(const Searched &searched, const FlightVideo::Ready &video)
{
    return searched.path == video.path && (searched.growing || searched.bytes == QFileInfo(video.path).size());
}

HintSearch::Searched *HintSearch::searchedOf(const FlightVideo::Ready &video)
{
    const auto searched =
        std::ranges::find_if(m_searched, [&video](const Searched &known) { return isSame(known, video); });
    return searched != m_searched.end() ? &*searched : nullptr;
}

const HintSearch::Searched *HintSearch::searchedOf(const FlightVideo::Ready &video) const
{
    return const_cast<HintSearch *>(this)->searchedOf(video);
}

// Results of another model stay on the screen until a new search is started.
bool HintSearch::isUpToDate(const Searched &searched) const
{
    const QString model = usedModel();
    return model.isEmpty() || searched.model == nameOfModel(model);
}

std::int64_t HintSearch::searchedUs(const FlightVideo::Ready &video) const
{
    const Searched *searched = searchedOf(video);
    if (!searched || !isUpToDate(*searched))
        return 0;
    // The length of a recording changes a little when its file is read.
    constexpr std::int64_t roundingUs = 100'000;
    const std::int64_t untilUs = m_thorough ? searched->thoroughUntilUs : searched->untilUs;
    return untilUs > 0 && untilUs + roundingUs >= video.index->durationUs ? video.index->durationUs : untilUs;
}

double HintSearch::progress() const
{
    std::int64_t doneUs = 0;
    std::int64_t allUs = 0;
    if (m_video) {
        for (const FlightVideo::Ready &video : m_video->readyVideos()) {
            doneUs += searchedUs(video);
            allUs += video.index->durationUs;
        }
    }
    return allUs > 0 ? double(doneUs) / double(allUs) : 0;
}

double HintSearch::behindS() const
{
    if (m_video) {
        for (const FlightVideo::Ready &video : m_video->readyVideos()) {
            if (video.growing)
                return double(video.index->durationUs - searchedUs(video)) / 1e6;
        }
    }
    return -1;
}

void HintSearch::start()
{
    if (isRunning() || !m_video || !flight() || !isModelFound())
        return;
    m_errorText.clear();
    m_tools = std::make_shared<Tools>();
    searchNext();
    emit progressChanged();
}

void HintSearch::stop()
{
    if (!isRunning())
        return;
    m_searchedPath.clear();
    m_waiting = false;
    m_tools.reset(); // the worker may still be using them
    m_watcher.cancel();
    m_livePicture = {};
    m_livePictureUs = -1;
    if (m_unsaved)
        save();
    emit progressChanged();
}

// What was left out during the flight is searched after it.
void HintSearch::endRecordings()
{
    for (const FlightVideo::Ready &video : m_video->readyVideos()) {
        const auto searched = std::ranges::find(m_searched, video.path, &Searched::path);
        if (video.growing || searched == m_searched.end() || !searched->growing)
            continue;
        searched->growing = false;
        searched->bytes = QFileInfo(video.path).size();
        for (const std::int64_t timeUs : std::exchange(searched->skippedUs, {})) {
            searched->untilUs = std::min(searched->untilUs, timeUs);
            searched->thoroughUntilUs = std::min(searched->thoroughUntilUs, timeUs);
        }
        m_unsaved = true;
    }
}

std::vector<std::int64_t> HintSearch::timesOf(const FlightVideo::Ready &video, std::int64_t fromUs,
                                              std::int64_t untilUs) const
{
    const auto viewAt = [this, videoUs = videoStartUs(video)](std::int64_t timeUs) {
        return m_coverage->videoViewAt(videoUs + timeUs);
    };
    return lookTimes(fromUs, untilUs, viewAt, m_coverage->ground());
}

void HintSearch::searchNext()
{
    m_searchedPath.clear();
    m_waiting = false;
    endRecordings();
    QList<FlightVideo::Ready> videos = m_video->readyVideos();
    // What the camera sees now comes first.
    std::ranges::stable_partition(videos, &FlightVideo::Ready::growing);
    const bool live = !videos.isEmpty() && videos.first().growing;

    for (const FlightVideo::Ready &video : std::as_const(videos)) {
        const Searched *known = searchedOf(video);
        const std::int64_t liveUs = video.growing && video.path == m_livePath ? m_livePictureUs : -1;
        const bool isNew = liveUs > (known && isUpToDate(*known) ? known->untilUs : 0);
        const std::int64_t fromUs = searchedUs(video);
        const std::int64_t endUs = video.index->durationUs;
        if (!isNew && fromUs >= endUs && (!known || known->skippedUs.empty()))
            continue;
        if (!known || !isUpToDate(*known)) {
            m_openedGroup = m_chosenHint = -1;
            const auto old = std::erase_if(m_searched, [&video](const Searched &one) { return one.path == video.path; });
            m_searched.push_back({.path = video.path,
                                  .bytes = QFileInfo(video.path).size(),
                                  .model = nameOfModel(usedModel()),
                                  .growing = video.growing,
                                  .number = ++m_searchedCount,
                                  .startS = video.startS});
            if (old > 0)
                placeAll();
        }
        Searched &searched = *searchedOf(video);

        if (isNew) {
            std::vector<std::int64_t> times = timesOf(video, searched.untilUs, liveUs);
            // The first one is where the last search ended.
            if (!searched.looks.empty() && searched.looks.back().timeUs == searched.untilUs)
                times.erase(times.begin());
            if (!times.empty()) {
                times.pop_back(); // the live picture is close enough
                searched.skippedUs.insert(searched.skippedUs.end(), times.begin(), times.end());
                search(video, {liveUs}, liveUs, m_livePicture);
                return;
            }
            // It is too early for the next one, but there may be time for an old one.
            if (!searched.skippedUs.empty() && searched.skippedUs.back() < endUs) {
                const std::int64_t timeUs = searched.skippedUs.back();
                searched.skippedUs.pop_back();
                search(video, {timeUs}, 0);
                return;
            }
            continue;
        }

        std::vector<std::int64_t> times = timesOf(video, fromUs, endUs);
        std::int64_t untilUs = endUs;
        if (times.empty()) {
            // There is time for the rest, the newest first.
            const std::size_t count = std::min(kLivePart, searched.skippedUs.size());
            times.assign(searched.skippedUs.end() - std::ptrdiff_t(count), searched.skippedUs.end());
            searched.skippedUs.resize(searched.skippedUs.size() - count);
            untilUs = 0;
        } else if (video.growing && times.size() > kLivePart) {
            std::vector<std::int64_t> chosen;
            for (std::size_t i = 0; i < times.size(); ++i) {
                // Evenly, and always the last one.
                const bool take = (i + 1) * kLivePart / times.size() > i * kLivePart / times.size();
                (take ? chosen : searched.skippedUs).push_back(times[i]);
            }
            times = std::move(chosen);
        } else if (live && times.size() > kLivePart) {
            untilUs = times[kLivePart];
            times.resize(kLivePart);
        }
        search(video, std::move(times), untilUs);
        return;
    }
    if (live) {
        m_searchedPath = videos.first().path;
        m_waiting = true;
    }
}

// Afterwards everything before the last time counts as searched.
void HintSearch::search(const FlightVideo::Ready &video, std::vector<std::int64_t> times, std::int64_t untilUs,
                        const QVideoFrame &picture)
{
    const Searched &searched = *searchedOf(video);
    m_searchedPath = video.path;
    auto promise = std::make_shared<QPromise<Step>>();
    m_watcher.setFuture(promise->future());
    // Leaves half of the computer to the operator.
    const int threadCount = std::clamp(QThread::idealThreadCount() / 2, 1, 4);
    QThreadPool::globalInstance()->start([promise, model = usedModel(), threadCount, path = video.path, index = video.index,
                                          times = std::move(times), untilUs, picture, thorough = m_thorough, tools = m_tools,
                                          usualUntilUs = untilUs > 0 ? searched.untilUs : 0,
                                          last = searched.looks.empty() ? std::nullopt : std::optional(searched.looks.back())]() mutable {
        promise->start();
        if (!tools->finder)
            tools->finder = std::make_unique<PersonFinder>(model.toStdWString(), threadCount);
        PersonFinder &finder = *tools->finder;
        std::optional<video::VideoFile> file;
        const auto pictureAt = [&](std::int64_t &timeUs) {
            if (!file)
                file.emplace(path, index);
            return rgbPictureAt(*file, timeUs);
        };
        QString error;
        if (!finder.errorText().empty())
            error = tr("The model cannot be used: %1").arg(QString::fromStdString(finder.errorText()));
        for (std::size_t i = 0; i < times.size() && error.isEmpty() && !promise->isCanceled(); ++i) {
            // The exact time of the picture: there it can be found again.
            std::int64_t timeUs = times[i];
            const QImage image = picture.isValid() ? picture.toImage().convertToFormat(QImage::Format_RGB888)
                                                   : pictureAt(timeUs);
            if (image.isNull()) {
                error = file && !file->errorText().isEmpty() ? file->errorText() : tr("The video is damaged.");
                break;
            }
            Step step{.timeUs = timeUs,
                      .untilUs = untilUs > 0 && i + 1 < times.size() ? times[i + 1] : untilUs,
                      .thorough = thorough};

            if (!last || timeUs > last->timeUs) {
                if (last && (tools->beforePath != path || tools->beforeUs != last->timeUs)) {
                    std::int64_t beforeUs = last->timeUs;
                    tools->before = smallPictureOf(dataOf(pictureAt(beforeUs)));
                }
                SmallPicture now = smallPictureOf(dataOf(image));
                const Look look = last ? nextLook(*last, tools->before, now, timeUs) : Look{.timeUs = timeUs};
                tools->before = std::move(now);
                tools->beforePath = path;
                tools->beforeUs = timeUs;
                last = step.look = look;
            }

            std::vector<Finding> findings;
            if (timeUs >= usualUntilUs)
                findings = finder.find(dataOf(image), PersonFinder::PictureSize::Half);
            if (thorough) {
                for (const Finding &finding : finder.find(dataOf(image), PersonFinder::PictureSize::Full))
                    findings.push_back(finding);
                findings = withoutRepeats(std::move(findings));
            }
            for (const Finding &finding : findings) {
                step.found.push_back({.box = {finding.box.left / image.width(), finding.box.top / image.height(),
                                                      finding.box.right / image.width(),
                                                      finding.box.bottom / image.height()},
                                              .confidence = finding.confidence,
                                              .jpeg = cutOut(image, finding.box)});
            }
            if (!finder.errorText().empty())
                error = tr("The model cannot be used: %1").arg(QString::fromStdString(finder.errorText()));
            else
                promise->addResult(std::move(step));
        }
        if (!error.isEmpty())
            promise->addResult(Step{.error = error});
        promise->finish();
    });
}

// The thorough search adds to what is known about a picture. The verdicts stay.
std::deque<HintSearch::Found> &HintSearch::addPicture(Searched &searched, const Step &step)
{
    std::deque<Found> &known = searched.pictures[step.timeUs];
    for (const Found &found : step.found) {
        const auto same = std::ranges::find_if(
            known, [&found](const Found &old) { return isSameThing(old.box, found.box); });
        if (same == known.end()) {
            known.push_back(found);
        } else if (found.confidence > same->confidence) {
            same->box = found.box;
            same->confidence = found.confidence;
            same->jpeg = found.jpeg;
        }
    }
    return known;
}

std::optional<Look> HintSearch::lookAt(const std::vector<Look> &looks, std::int64_t timeUs)
{
    const auto next = std::ranges::lower_bound(looks, timeUs, {}, &Look::timeUs);
    if (next == looks.end())
        return std::nullopt;
    if (next->timeUs == timeUs)
        return *next;
    if (next == looks.begin())
        return std::nullopt;
    const Look &last = *std::prev(next);
    const double part = double(timeUs - last.timeUs) / double(next->timeUs - last.timeUs);
    if (std::abs(next->right - last.right) >= kUnknownWay / 2)
        return std::nullopt;
    return Look{timeUs, std::lerp(last.right, next->right, part), std::lerp(last.down, next->down, part)};
}

std::optional<PicturePlace> HintSearch::groundShift(const std::vector<Look> &looks, std::int64_t fromUs, std::int64_t toUs)
{
    const std::optional<Look> from = lookAt(looks, fromUs);
    const std::optional<Look> to = lookAt(looks, toUs);
    if (!from || !to || std::abs(to->right - from->right) >= kUnknownWay / 2)
        return std::nullopt;
    return PicturePlace{from->right - to->right, from->down - to->down};
}

bool HintSearch::showOtherPlaces(const std::vector<Look> &looks, std::int64_t fromUs, std::int64_t toUs)
{
    const auto [firstUs, lastUs] = std::minmax(fromUs, toUs);
    auto look = std::ranges::upper_bound(looks, firstUs, {}, &Look::timeUs);
    if (look == looks.begin() && look != looks.end())
        ++look;
    for (; look != looks.end() && std::prev(look)->timeUs < lastUs; ++look) {
        if (std::abs(look->right - std::prev(look)->right) >= (kUnknownWay + kOtherPlace) / 2)
            return true;
    }
    return false;
}

void HintSearch::followCamera(const QVideoFrame &picture, double timeS)
{
    if (!isRunning())
        return;
    if (m_livePath != m_video->currentPath() || !m_cameraPath) {
        m_livePath = m_video->currentPath();
        m_liveLooks.clear();
        m_cameraPath = std::make_shared<CameraPath>();
    }
    const std::int64_t timeUs = std::llround(timeS * 1e6);
    m_livePicture = picture;
    m_livePictureUs = timeUs;
    if (m_waiting)
        searchNext();
    if (m_measuring)
        return;
    m_measuring = true;
    std::erase_if(m_liveLooks, [timeUs](const Look &look) { return look.timeUs < timeUs - kLiveLooksUs; });
    auto promise = std::make_shared<QPromise<Look>>();
    m_lookWatcher.setFuture(promise->future());
    QThreadPool::globalInstance()->start([promise, picture, timeUs, path = m_cameraPath] {
        promise->start();
        promise->addResult(path->add(smallPictureOf(picture), timeUs));
        promise->finish();
    });
}

void HintSearch::takeSteps(int begin, int end)
{
    const auto searched = std::ranges::find(m_searched, m_searchedPath, &Searched::path);
    if (!isRunning() || searched == m_searched.end())
        return;
    const QList<FlightVideo::Ready> videos = m_video->readyVideos();
    const auto video = std::ranges::find(videos, m_searchedPath, &FlightVideo::Ready::path);
    bool found = false;
    for (int i = begin; i < end; ++i) {
        const Step step = m_watcher.resultAt(i);
        if (!step.error.isEmpty()) {
            m_errorText = step.error;
            break;
        }
        searched->untilUs = std::max(searched->untilUs, step.untilUs);
        if (step.thorough)
            searched->thoroughUntilUs = std::max(searched->thoroughUntilUs, step.untilUs);
        if (step.look)
            searched->looks.push_back(*step.look);
        if (!step.found.empty() && video != videos.end()) {
            place(*video, *searched, step.timeUs, addPicture(*searched, step));
            found = true;
        }
        m_unsaved = true;
    }
    if (found)
        showHints();
    else
        updateMarks();
    emit progressChanged();
}

void HintSearch::finishVideo()
{
    if (!isRunning() || m_watcher.isCanceled())
        return;
    if (m_errorText.isEmpty() && m_video)
        searchNext();
    else
        m_searchedPath.clear();
    if (!isRunning())
        m_tools.reset();
    if (m_unsaved && !isRunning())
        save();
    emit progressChanged();
}

void HintSearch::judge(int hint, Verdict verdict)
{
    if (hint < 0 || hint >= int(m_hints.size()))
        return;
    // One marker of a group stands for all of it, so the others still need one.
    const Verdict before = Verdict(m_hints[hint].item.verdict);
    if (markerOf(m_hints[hint].item)) {
        std::vector<int> others;
        for (const std::size_t other : m_book.groups()[m_book.hints()[hint].group].hints) {
            if (int(other) != hint && m_hints[other].item.verdict == before)
                others.push_back(int(other));
        }
        if (!others.empty()
            && std::ranges::none_of(others, [this](int other) { return markerOf(m_hints[other].item).has_value(); }))
            addMarker(others, before);
    }
    judge(std::vector{hint}, verdict);
}

void HintSearch::judgeGroup(int group, Verdict verdict)
{
    if (group < 0 || group >= int(m_book.groups().size()))
        return;
    std::vector<int> hints;
    for (const std::size_t hint : m_book.groups()[group].hints) {
        if ((m_hints[hint].item.verdict == Unchecked) != (verdict == Unchecked))
            hints.push_back(int(hint));
    }
    if (!hints.empty())
        judge(hints, verdict);
}

void HintSearch::judge(const std::vector<int> &hints, Verdict verdict)
{
    for (const int number : hints) {
        Hint &hint = m_hints[number];
        if (const auto marker = markerOf(hint.item))
            m_coverage->notes()->removeMarker(int(*marker));
        for (Found *found : hint.found)
            found->verdict = found == hint.shown ? verdict : Unchecked;
        updateHint(hint);
    }
    if (verdict == Person || verdict == Clue)
        addMarker(hints, verdict);
    m_unsaved = true;
    showHints();
    if (!isRunning())
        save();
}

// The camera angle may be unknown, but the drone was not far away. A video without telemetry has no place
// at all, so there the verdict is only in the list.
QGeoCoordinate HintSearch::markerPlaceOf(const HintItem &hint) const
{
    if (hint.coordinate.isValid())
        return hint.coordinate;
    const PositionSample *drone = flight()->vehicle()->positions.latestAt(flight()->timestampAt(hint.timeS));
    return drone ? QGeoCoordinate(drone->latitudeDeg, drone->longitudeDeg) : QGeoCoordinate();
}

std::optional<qsizetype> HintSearch::markerOf(const HintItem &hint) const
{
    const QGeoCoordinate coordinate = markerPlaceOf(hint);
    const QList<MarkerItem> markers = m_coverage->notes()->markers();
    const auto found = std::ranges::find_if(markers, [&](const MarkerItem &marker) {
        return coordinate.isValid() && std::abs(marker.timeS - hint.timeS) < 1e-6 && marker.coordinate == coordinate;
    });
    return found != markers.end() ? std::optional(found - markers.begin()) : std::nullopt;
}

// One marker for all of them, at the surest one.
void HintSearch::addMarker(const std::vector<int> &hints, Verdict verdict)
{
    const HintItem &best =
        m_hints[*std::ranges::max_element(hints, {}, [this](int hint) { return m_hints[hint].item.percent; })].item;
    const QGeoCoordinate coordinate = markerPlaceOf(best);
    if (!coordinate.isValid())
        return;
    const int count = int(hints.size());
    const QString name = verdict == Person
        ? (count > 1 ? tr("Possibly people: %1").arg(count) : tr("Possibly a person"))
        : (count > 1 ? tr("Clues: %1").arg(count) : tr("A clue"));
    QString note = tr("Found in the video, %1%").arg(best.percent);
    if (!best.coordinate.isValid())
        note += ' ' + tr("This is the place of the drone: the direction of the camera is unknown.");
    m_coverage->notes()->addMarker(coordinate, best.timeS, name, note,
                                   verdict == Person ? FlightNotes::Person : FlightNotes::Clue);
}

void HintSearch::requestUpdate()
{
    if (m_updatePending)
        return;
    m_updatePending = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_updatePending = false;
            // The video that is being searched may have been removed.
            if (isRunning()
                && (!m_video || !std::ranges::any_of(m_video->readyVideos(), [this](const FlightVideo::Ready &video) {
                        return video.path == m_searchedPath;
                    }))) {
                stop();
            }
            if (m_video) {
                endRecordings();
                if (m_waiting)
                    searchNext();
            }
            if (isPlacedAnew())
                placeAll();
            updateDetail();
            emit progressChanged();
        },
        Qt::QueuedConnection);
}

HintSearch::PlaceSource HintSearch::placeSource() const
{
    if (!m_coverage || !flight() || !flight()->vehicle())
        return {};
    // During a flight more and more of the same ground is read. What was found already stays where it is.
    const void *ground = &m_coverage->ground();
    if (flight()->isReceived())
        ground = m_coverage->isGroundKnown() ? flight() : nullptr;
    return {.direction = m_coverage->cameraDirection(),
            .fovDeg = m_coverage->fovFromLog() && m_coverage->fovInLog() ? 0 : m_coverage->horizontalFovDeg(),
            .videoSize = m_coverage->videoSize(),
            .ground = ground};
}

bool HintSearch::isPlacedAnew() const
{
    // While a camera films, the time of its first picture gets a little better.
    constexpr double roundingS = 0.1;
    if (m_placeSource != placeSource())
        return true;
    const QList<FlightVideo::Ready> videos = m_video ? m_video->readyVideos() : QList<FlightVideo::Ready>();
    return std::ranges::any_of(m_searched, [&videos](const Searched &searched) {
        const auto video =
            std::ranges::find_if(videos, [&searched](const FlightVideo::Ready &one) { return isSame(searched, one); });
        if (video == videos.end() || !searched.startS)
            return searched.startS.has_value() != (video != videos.end());
        const double movedS = std::abs(video->startS - *searched.startS);
        return movedS > (video->fromArrival ? roundingS : 1e-6);
    });
}

// Everything from the beginning: another flight, or the user has changed something.
void HintSearch::placeAll()
{
    // What the operator was looking at is still open afterwards.
    const Found *chosen = m_chosenHint >= 0 ? m_hints[m_chosenHint].shown : nullptr;
    const Found *opened = m_openedGroup >= 0
        ? m_hints[chosen ? std::size_t(m_chosenHint) : m_book.groups()[m_openedGroup].hints.front()].shown : nullptr;
    m_book = {};
    m_hints.clear();
    m_tracks.clear();
    m_details.clear();
    m_unknownLooks = 0;
    m_placeSource = placeSource();
    for (Searched &searched : m_searched) {
        searched.startS.reset();
        for (auto &[timeUs, findings] : searched.pictures) {
            for (Found &found : findings)
                found.numbers.reset();
        }
    }
    QList<FlightVideo::Ready> videos = m_video ? m_video->readyVideos() : QList<FlightVideo::Ready>();
    std::ranges::stable_sort(videos, {}, &FlightVideo::Ready::startS);
    for (const FlightVideo::Ready &video : std::as_const(videos)) {
        if (Searched *searched = searchedOf(video)) {
            searched->startS = video.startS;
            for (auto &[timeUs, findings] : searched->pictures)
                place(video, *searched, timeUs, findings);
        }
    }
    m_chosenHint = chosen && chosen->numbers ? int(chosen->numbers->hint) : -1;
    m_openedGroup = opened && opened->numbers ? int(m_book.hints()[opened->numbers->hint].group) : -1;
    showHints();
}

// Gives the findings of one picture their places among the others.
void HintSearch::place(const FlightVideo::Ready &video, Searched &searched, std::int64_t timeUs, std::deque<Found> &findings)
{
    if (!flight() || !flight()->vehicle())
        return;
    if (!searched.startS)
        searched.startS = video.startS;
    const std::int64_t timestampUs = videoStartUs(video) + timeUs;
    const double heightPart = double(video.index->pictureSize.height()) / std::max(video.index->pictureSize.width(), 1);
    const auto view = m_coverage->videoViewAt(timestampUs);
    const std::optional<Look> look = lookAt(searched.looks, timeUs);
    std::vector<Found *> added;
    std::vector<Sighting> sightings;
    for (Found &found : findings) {
        if (found.numbers) {
            updateHint(m_hints[found.numbers->hint]);
            continue;
        }
        if (found.percent() < m_leastPercent)
            continue;
        found.timestampUs = timestampUs;
        found.place = view ? groundOf(*view, feetOf(found.box), m_coverage->ground()) : std::nullopt;
        // Nothing else is there, so nothing is joined with it.
        const Look onStrip = look ? *look : Look{.right = -kUnknownWay * double(++m_unknownLooks)};
        added.push_back(&found);
        sightings.push_back({.place = found.place,
                             .onStrip = {onStrip.right + found.box.left, onStrip.down + found.box.top * heightPart,
                                         onStrip.right + found.box.right, onStrip.down + found.box.bottom * heightPart}});
    }
    const std::vector<HintBook::Numbers> numbers = m_book.add(searched.number, timestampUs, sightings);
    m_hints.resize(m_book.hints().size());
    for (std::size_t i = 0; i < added.size(); ++i) {
        added[i]->numbers = numbers[i];
        if (numbers[i].track >= m_tracks.size())
            m_tracks.resize(numbers[i].track + 1);
        Track &track = m_tracks[numbers[i].track];
        track.searched = &searched;
        track.seen.insert(std::ranges::upper_bound(track.seen, timeUs, {}, &Seen::timeUs), {timeUs, added[i]});
        Hint &hint = m_hints[numbers[i].hint];
        hint.item.number = int(numbers[i].hint);
        hint.found.push_back(added[i]);
        updateHint(hint);
    }
}

void HintSearch::updateHint(Hint &hint) const
{
    const auto toCoordinate = [this](const std::optional<GroundPoint> &place) {
        if (!place)
            return QGeoCoordinate();
        const GeoPoint geo = m_coverage->flightFrame().toGeo(*place);
        return QGeoCoordinate(geo.latitudeDeg, geo.longitudeDeg);
    };
    const auto judged = std::ranges::find_if(hint.found, [](const Found *found) { return found->verdict != Unchecked; });
    const Found *shown =
        judged != hint.found.end() ? *judged : *std::ranges::max_element(hint.found, {}, &Found::confidence);
    hint.item.verdict = shown->verdict;
    hint.item.pictureCount = int(hint.found.size());
    if (hint.shown == shown && hint.item.percent == shown->percent())
        return;
    hint.shown = shown;
    hint.item.percent = shown->percent();
    hint.item.timeS = flight()->secondsAt(shown->timestampUs);
    hint.item.coordinate = toCoordinate(shown->place);
    hint.item.firstCoordinate = toCoordinate(m_book.hints()[std::size_t(hint.item.number)].place);
    hint.item.picture = QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(shown->jpeg.toBase64());
}

void HintSearch::showHints()
{
    const QList<HintItem> before = std::exchange(m_items, {});
    const int uncheckedBefore = std::exchange(m_uncheckedCount, 0);
    const int checkedBefore = std::exchange(m_checkedCount, 0);
    for (const Hint &hint : m_hints) {
        ++(hint.item.verdict == Unchecked ? m_uncheckedCount : m_checkedCount);
        if (isShown(hint))
            m_items.append(hint.item);
    }

    QList<HintGroupItem> groups;
    m_hiddenGroupCount = 0;
    for (std::size_t number = 0; number < m_book.groups().size(); ++number) {
        HintGroupItem group{.number = int(number)};
        for (const std::size_t one : m_book.groups()[number].hints) {
            const Hint &hint = m_hints[one];
            if (!isShown(hint))
                continue;
            ++group.count;
            group.uncheckedCount += hint.item.verdict == Unchecked ? 1 : 0;
            if (group.count == 1)
                group.timeS = flight()->secondsAt(m_book.hints()[one].range.startUs);
            if (group.count == 1 || hint.item.percent > group.best.percent)
                group.best = hint.item;
        }
        if (group.count > 0)
            groups.append(group);
    }
    if (groups.size() > maxGroups) {
        std::ranges::stable_sort(groups, std::greater{}, [this](const HintGroupItem &group) {
            return group.number == m_openedGroup ? 101 : group.best.percent;
        });
        m_hiddenGroupCount = int(groups.size()) - maxGroups;
        groups.resize(maxGroups);
        std::ranges::sort(groups, {}, &HintGroupItem::number);
    }
    m_groups.setItems(groups);
    showOpened();
    // A live flight changes every second, its hints do not.
    if (m_items != before || m_uncheckedCount != uncheckedBefore || m_checkedCount != checkedBefore)
        emit hintsChanged();
    updateMarks();
}

void HintSearch::showOpened()
{
    QList<HintItem> hints;
    if (m_openedGroup >= 0) {
        for (const std::size_t hint : m_book.groups()[m_openedGroup].hints) {
            if (isShown(m_hints[hint]))
                hints.append(m_hints[hint].item);
        }
        if (hints.isEmpty())
            m_openedGroup = -1;
        else if (const auto next = std::ranges::lower_bound(hints, m_chosenHint, {}, &HintItem::number); next != hints.end())
            m_chosenHint = next->number;
        else
            m_chosenHint = hints.last().number;
    }
    m_openedHints.setItems(hints);
    emit chosenChanged();
}

HintItem HintSearch::hint(int number) const
{
    return number >= 0 && number < int(m_hints.size()) ? m_hints[number].item : HintItem();
}

void HintSearch::openGroup(int group)
{
    const auto &shown = m_groups.items();
    const auto opened = std::ranges::find(shown, group, &HintGroupItem::number);
    m_openedGroup = opened != shown.end() ? group : -1;
    m_chosenHint = opened != shown.end() ? opened->best.number : -1;
    showOpened();
}

void HintSearch::chooseHint(int number)
{
    if (number < 0 || number >= int(m_hints.size()))
        return;
    const auto &shown = m_groups.items();
    const auto group = std::ranges::find(shown, int(m_book.hints()[number].group), &HintGroupItem::number);
    m_openedGroup = group != shown.end() && group->count > 1 ? group->number : -1;
    m_chosenHint = number;
    showOpened();
}

// A live flight goes on for a long time, so only its new part is looked at.
void HintSearch::updateDetail()
{
    constexpr double stepS = 2;
    const QList<TimelineSpan> spans =
        m_video && flight() && flight()->vehicle() ? m_video->spans() : QList<TimelineSpan>();
    m_details.resize(spans.size());
    int seenCount = 0;
    int smallCount = 0;
    for (qsizetype i = 0; i < spans.size(); ++i) {
        Detail &detail = m_details[i];
        if (std::abs(detail.fromS - spans[i].startS) > stepS || detail.untilS > spans[i].endS + stepS || detail.untilS == 0)
            detail = {.fromS = spans[i].startS, .untilS = spans[i].startS};
        for (; detail.untilS < spans[i].endS; detail.untilS += stepS) {
            const auto view = m_coverage->videoViewAt(flight()->timestampAt(detail.untilS));
            const auto personPx = view ? longestPersonPx(*view, m_coverage->ground()) : std::nullopt;
            if (!personPx)
                continue;
            ++detail.seenCount;
            detail.smallCount += *personPx < kSmallestPersonPx ? 1 : 0;
        }
        seenCount += detail.seenCount;
        smallCount += detail.smallCount;
    }
    const int percent = seenCount > 0 ? int(std::lround(100.0 * smallCount / seenCount)) : 0;
    if (std::exchange(m_tooSmallPercent, percent) != percent)
        emit hintsChanged();
}

// The pictures themselves tell how the ground moves. The telemetry of a video is late or early by a part of
// a second, and in a turn a frame that follows it is next to the person.
void HintSearch::updateMarks()
{
    struct Mark {
        HintMarkItem item;
        std::size_t hint = 0;
        std::int64_t awayUs = 0; // from the only picture that it is made of, or 0
    };
    std::vector<Mark> found;
    const QList<FlightVideo::Ready> videos =
        m_video && m_video->isAtCursor() && flight() ? m_video->readyVideos() : QList<FlightVideo::Ready>();
    for (const FlightVideo::Ready &video : videos) {
        const Searched *searched = video.path == m_video->currentPath() ? searchedOf(video) : nullptr;
        if (!searched || searched->looks.empty())
            continue;
        const bool live = m_video->isLive();
        if (live && (m_livePath != video.path || m_liveLooks.empty()))
            continue;
        const std::vector<Look> &looks = live ? m_liveLooks : searched->looks;
        const std::int64_t nowUs =
            live ? m_liveLooks.back().timeUs : std::llround((flight()->positionS() - video.startS) * 1e6);
        const auto view = m_coverage->videoViewAt(videoStartUs(video) + nowUs);
        const double heightPart = double(video.index->pictureSize.height()) / std::max(video.index->pictureSize.width(), 1);

        const auto withPicture = [&](const Seen &seen) -> std::optional<PictureBox> {
            const auto shift = seen.timeUs == nowUs ? PicturePlace{} : groundShift(looks, seen.timeUs, nowUs);
            return shift ? std::optional(moved(seen.found->box, shift->right, shift->down / heightPart)) : std::nullopt;
        };
        // Water and even grass give nothing to compare.
        const auto withTelemetry = [&](const Seen &seen) -> std::optional<PictureBox> {
            if (showOtherPlaces(looks, seen.timeUs, nowUs))
                return std::nullopt;
            const auto feet =
                view && seen.found->place ? pictureOf(*view, *seen.found->place, m_coverage->ground()) : std::nullopt;
            const PicturePlace old = feetOf(seen.found->box);
            return feet ? std::optional(moved(seen.found->box, feet->right - old.right, feet->down - old.down)) : std::nullopt;
        };

        for (const auto &[shownIn, track] : m_tracks) {
            if (shownIn != searched || track.front().timeUs > nowUs + kMarkPauseUs
                || track.back().timeUs < nowUs - kLiveLooksUs)
                continue;
            const auto next = std::ranges::lower_bound(track, nowUs, {}, &Seen::timeUs);
            const Seen *after = next != track.end() ? &*next : nullptr;
            const Seen *before = next != track.begin() ? &*std::prev(next) : nullptr;
            const Seen &closest =
                !after || (before && nowUs - before->timeUs < after->timeUs - nowUs) ? *before : *after;
            const std::size_t hint = closest.found->numbers->hint;
            const int verdict = m_hints[hint].item.verdict;
            if (verdict == Mistake)
                continue;

            std::int64_t awayUs = std::abs(closest.timeUs - nowUs);
            std::optional<PictureBox> box = withPicture(closest);
            if (live) {
                // Only what the last searched picture has: people walk, and the camera may come closer.
                if (closest.timeUs < searched->looks.back().timeUs)
                    continue;
                if (!box)
                    box = withTelemetry(closest);
            } else if (before && after && after->timeUs - before->timeUs <= kMarkPauseUs) {
                const auto first = withPicture(*before);
                const auto last = withPicture(*after);
                if (first && last) {
                    box = between(*first, *last, double(nowUs - before->timeUs) / double(after->timeUs - before->timeUs));
                    awayUs = 0;
                }
            }
            if (!live && awayUs > 0) {
                if (!box && awayUs <= kMarkUs)
                    box = withTelemetry(closest);
                else if (awayUs > kRoughMarkUs)
                    continue;
                if (!box && !view && awayUs <= kRoughMarkUs && !showOtherPlaces(looks, closest.timeUs, nowUs))
                    box = closest.found->box;
            }
            const PicturePlace middle = box ? centerOf(*box) : PicturePlace{-1, -1};
            if (middle.right < 0 || middle.right > 1 || middle.down < 0 || middle.down > 1)
                continue;
            found.push_back({.item = {.box = QRectF(QPointF(box->left, box->top), QPointF(box->right, box->bottom)),
                                      .percent = closest.found->percent(),
                                      .verdict = verdict},
                             .hint = hint,
                             .awayUs = live ? 0 : awayUs});
        }
    }
    QList<HintMarkItem> marks;
    for (const Mark &mark : found) {
        // One person whose pictures could not be joined, the telemetry says so.
        const bool isRepeated = mark.awayUs > 0 && std::ranges::any_of(found, [&mark](const Mark &other) {
            return other.hint == mark.hint && other.awayUs < mark.awayUs;
        });
        if (!isRepeated)
            marks.append(mark.item);
    }
    if (m_marks == marks)
        return;
    m_marks = marks;
    emit marksChanged();
}

void HintSearch::load()
{
    stop();
    finishWriting(); // it may be the same file
    m_openedGroup = m_chosenHint = -1;
    m_tracks.clear();
    m_hints.clear();
    m_searched.clear();
    m_unsaved = false;
    m_errorText.clear();
    m_filePath = hintsPathOf(flight() ? flight()->flightId() : QString());
    const std::optional<QJsonObject> saved = m_filePath.isEmpty() ? QJsonObject() : readJsonFile(m_filePath);
    if (!saved)
        m_errorText = tr("The hints for this flight could not be read. Search again.");
    for (const QJsonValue video : saved.value_or(QJsonObject())[QLatin1String("videos")].toArray()) {
        Searched searched{.path = video[QLatin1String("path")].toString(),
                          .bytes = video[QLatin1String("bytes")].toInteger(),
                          .model = video[QLatin1String("model")].toString(),
                          .untilUs = video[QLatin1String("untilUs")].toInteger(),
                          .thoroughUntilUs = video[QLatin1String("thoroughUntilUs")].toInteger(),
                          .number = ++m_searchedCount};
        for (const QJsonValue saidPicture : video[QLatin1String("pictures")].toArray()) {
            std::deque<Found> &findings = searched.pictures[saidPicture[QLatin1String("timeUs")].toInteger()];
            for (const QJsonValue said : saidPicture[QLatin1String("found")].toArray()) {
                const QJsonValue box = said[QLatin1String("box")];
                findings.push_back(
                    {.box = {box[0].toDouble(), box[1].toDouble(), box[2].toDouble(), box[3].toDouble()},
                     .confidence = said[QLatin1String("confidence")].toDouble(),
                     .jpeg = QByteArray::fromBase64(said[QLatin1String("picture")].toString().toLatin1()),
                     .verdict = Verdict(std::clamp(said[QLatin1String("verdict")].toInt(), int(Unchecked), int(Mistake)))});
            }
        }
        for (const QJsonValue look : video[QLatin1String("looks")].toArray())
            searched.looks.push_back({look[0].toInteger(), look[1].toDouble(), look[2].toDouble()});
        m_searched.push_back(std::move(searched));
    }
    placeAll();
    requestUpdate();
}

void HintSearch::save()
{
    if (m_filePath.isEmpty())
        return;
    // Everything new is written together as soon as the file is ready.
    m_unsaved = m_writing;
    if (m_writing)
        return;
    m_writing = true;
    m_writer.start([this, videos = m_searched, path = m_filePath] {
        const QString problem = writeJsonFile(path, jsonOf(videos));
        QMetaObject::invokeMethod(this, [this, problem] {
            m_writing = false;
            if (!problem.isEmpty()) {
                m_errorText = tr("The hints could not be saved: %1").arg(problem);
                emit progressChanged();
            }
            if (m_unsaved && !isRunning())
                save();
        }, Qt::QueuedConnection);
    });
}

void HintSearch::finishWriting()
{
    m_writer.waitForDone();
    m_writing = false;
    if (!m_unsaved)
        return;
    save();
    m_writer.waitForDone();
    m_writing = false;
}

QJsonObject HintSearch::jsonOf(const std::list<Searched> &searchedVideos)
{
    QJsonArray videos;
    for (const Searched &searched : searchedVideos) {
        // The pictures that were left out are searched next time.
        const std::int64_t completeUs =
            searched.skippedUs.empty() ? searched.untilUs : std::ranges::min(searched.skippedUs);
        QJsonArray pictures;
        for (const auto &[timeUs, findings] : searched.pictures) {
            QJsonArray things;
            for (const Found &found : findings) {
                things.append(QJsonObject{
                    {QStringLiteral("box"), QJsonArray{found.box.left, found.box.top, found.box.right, found.box.bottom}},
                    {QStringLiteral("confidence"), found.confidence},
                    {QStringLiteral("picture"), QString::fromLatin1(found.jpeg.toBase64())},
                    {QStringLiteral("verdict"), int(found.verdict)}});
            }
            pictures.append(QJsonObject{{QStringLiteral("timeUs"), qint64(timeUs)},
                                        {QStringLiteral("found"), things}});
        }
        QJsonArray looks;
        for (const Look &look : searched.looks)
            looks.append(QJsonArray{qint64(look.timeUs), look.right, look.down});
        videos.append(QJsonObject{{QStringLiteral("path"), searched.path},
                                  {QStringLiteral("bytes"), searched.bytes},
                                  {QStringLiteral("model"), searched.model},
                                  {QStringLiteral("untilUs"), qint64(std::min(searched.untilUs, completeUs))},
                                  {QStringLiteral("thoroughUntilUs"),
                                   qint64(std::min(searched.thoroughUntilUs, completeUs))},
                                  {QStringLiteral("looks"), looks},
                                  {QStringLiteral("pictures"), pictures}});
    }
    return {{QStringLiteral("version"), 1}, {QStringLiteral("videos"), videos}};
}
