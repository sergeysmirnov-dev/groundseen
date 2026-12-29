// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/hint_search.h"

#include "hints/hint_places.h"
#include "hints/person_finder.h"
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
#include <optional>
#include <utility>

using namespace groundseen;

namespace {

// Even a fast drone moves only a part of the picture in this time.
constexpr std::int64_t kStepUs = 1'000'000;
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

} // namespace

int HintSearch::Found::percent() const
{
    return int(std::lround(confidence * 100));
}

HintSearch::HintSearch(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcherBase::resultsReadyAt, this, &HintSearch::takeSteps);
    connect(&m_watcher, &QFutureWatcherBase::finished, this, &HintSearch::finishVideo);
}

HintSearch::~HintSearch()
{
    m_watcher.disconnect(this);
    m_watcher.cancel();
    if (m_unsaved)
        save();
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
    if (flight())
        connect(flight(), &FlightReplay::positionChanged, this, &HintSearch::updateMarks, Qt::UniqueConnection);
    load();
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
    updateHints();
}

void HintSearch::setShowChecked(bool show)
{
    if (m_showChecked == show)
        return;
    m_showChecked = show;
    emit showCheckedChanged();
    updateHints();
}

// The video may begin before the flight.
std::int64_t HintSearch::videoStartUs(const FlightVideo::Ready &video) const
{
    return flight()->timestampAt(0) + std::llround(video.startS * 1e6);
}

HintSearch::Searched *HintSearch::searchedOf(const FlightVideo::Ready &video)
{
    const auto searched = std::ranges::find(m_searched, video.path, &Searched::path);
    return searched != m_searched.end() && searched->bytes == QFileInfo(video.path).size() ? &*searched : nullptr;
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
    return searched && isUpToDate(*searched) ? std::min(searched->untilUs, video.index->durationUs) : 0;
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

void HintSearch::start()
{
    if (isRunning() || !m_video || !flight() || !isModelFound())
        return;
    m_errorText.clear();
    searchNext();
    emit progressChanged();
}

void HintSearch::stop()
{
    if (!isRunning())
        return;
    m_searchedPath.clear();
    m_watcher.cancel();
    if (m_unsaved)
        save();
    emit progressChanged();
}

void HintSearch::searchNext()
{
    m_searchedPath.clear();
    const QList<FlightVideo::Ready> videos = m_video->readyVideos();
    const auto next = std::ranges::find_if(
        videos, [this](const FlightVideo::Ready &video) { return searchedUs(video) < video.index->durationUs; });
    if (next == videos.end())
        return;

    const QString model = usedModel();
    if (const Searched *searched = searchedOf(*next); !searched || !isUpToDate(*searched)) {
        std::erase_if(m_searched, [&next](const Searched &old) { return old.path == next->path; });
        m_searched.push_back({.path = next->path, .bytes = QFileInfo(next->path).size(), .model = nameOfModel(model)});
        updateHints();
    }
    m_searchedPath = next->path;

    auto promise = std::make_shared<QPromise<Step>>();
    m_watcher.setFuture(promise->future());
    // Leaves half of the computer to the operator.
    const int threadCount = std::clamp(QThread::idealThreadCount() / 2, 1, 4);
    QThreadPool::globalInstance()->start([promise, model, threadCount, path = next->path, index = next->index,
                                          fromUs = searchedUs(*next)] {
        promise->start();
        PersonFinder finder(model.toStdWString(), threadCount);
        video::VideoFile file(path, index);
        QString error = file.errorText();
        if (!finder.errorText().empty())
            error = tr("The model cannot be used: %1").arg(QString::fromStdString(finder.errorText()));
        for (std::int64_t timeUs = fromUs; timeUs < index->durationUs && error.isEmpty() && !promise->isCanceled();
             timeUs += kStepUs) {
            const auto picture = file.pictureAt(timeUs);
            const QImage image = picture ? picture->frame.toImage().convertToFormat(QImage::Format_RGB888) : QImage();
            if (image.isNull()) {
                error = tr("The video is damaged.");
                break;
            }
            // The exact time of the picture: there it can be found again.
            Step step{.picture = {.timeUs = picture->timeUs}};
            for (const Finding &finding : finder.find({.rgb = image.constBits(),
                                                       .widthPx = image.width(),
                                                       .heightPx = image.height(),
                                                       .bytesPerLine = image.bytesPerLine()})) {
                step.picture.found.push_back({.box = {finding.box.left / image.width(), finding.box.top / image.height(),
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

void HintSearch::takeSteps(int begin, int end)
{
    const auto searched = std::ranges::find(m_searched, m_searchedPath, &Searched::path);
    if (!isRunning() || searched == m_searched.end())
        return;
    bool found = false;
    for (int i = begin; i < end; ++i) {
        const Step step = m_watcher.resultAt(i);
        if (!step.error.isEmpty()) {
            m_errorText = step.error;
            break;
        }
        searched->untilUs += kStepUs;
        if (!step.picture.found.empty()) {
            searched->pictures.push_back(step.picture);
            found = true;
        }
        m_unsaved = true;
    }
    if (found)
        updateHints();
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
    if (m_unsaved && !isRunning())
        save();
    emit progressChanged();
}

void HintSearch::judge(int index, Verdict verdict)
{
    if (index < 0 || index >= int(m_hints.size()))
        return;
    FlightNotes &notes = *m_coverage->notes();
    const HintItem item = m_hints[index].item;
    for (Found *found : m_hints[index].found)
        found->verdict = Unchecked;
    m_hints[index].found.front()->verdict = verdict;

    // The camera angle may be unknown, but the drone was not far away.
    QGeoCoordinate coordinate = item.coordinate;
    if (!coordinate.isValid()) {
        const PositionSample *drone = flight()->vehicle()->positions.latestAt(flight()->timestampAt(item.timeS));
        if (drone)
            coordinate = {drone->latitudeDeg, drone->longitudeDeg};
    }
    const QList<MarkerItem> markers = notes.markers();
    const auto old = std::ranges::find_if(markers, [&](const MarkerItem &marker) {
        return std::abs(marker.timeS - item.timeS) < 1e-6 && marker.coordinate == coordinate;
    });
    if (old != markers.end())
        notes.removeMarker(int(old - markers.begin()));
    if (verdict == Person || verdict == Clue) {
        QString note = tr("Found in the video, %1%").arg(item.percent);
        if (!item.coordinate.isValid())
            note += ' ' + tr("This is the place of the drone: the direction of the camera is unknown.");
        notes.addMarker(coordinate, item.timeS, verdict == Person ? tr("Possibly a person") : tr("A clue"), note);
    }
    m_unsaved = true;
    updateHints();
    if (!isRunning())
        save();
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
            updateDetail();
            updateHints();
            emit progressChanged();
        },
        Qt::QueuedConnection);
}

void HintSearch::updateHints()
{
    m_hints.clear();
    m_items.clear();
    m_uncheckedCount = 0;
    m_checkedCount = 0;

    std::vector<Sighting> sightings;
    std::vector<Found *> located; // one for each sighting
    if (m_video && flight() && flight()->vehicle()) {
        const LocalFrame frame = m_coverage->flightFrame();
        struct Place {
            Sighting sighting;
            Found *found = nullptr;
        };
        std::vector<Place> places;
        for (const FlightVideo::Ready &video : m_video->readyVideos()) {
            Searched *searched = searchedOf(video);
            if (!searched)
                continue;
            for (SearchedPicture &picture : searched->pictures) {
                const std::int64_t timestampUs = videoStartUs(video) + picture.timeUs;
                const auto view = m_coverage->videoViewAt(timestampUs);
                for (Found &found : picture.found) {
                    if (found.percent() < m_leastPercent)
                        continue;
                    const auto ground = view ? groundOf(*view, feetOf(found.box), m_coverage->ground()) : std::nullopt;
                    if (ground) {
                        places.push_back({{.timestampUs = timestampUs,
                                           .finding = {.box = found.box, .confidence = found.confidence},
                                           .place = *ground},
                                          &found});
                    } else {
                        // Nothing tells whether two pictures show the same person.
                        m_hints.push_back({.item = {.timeS = flight()->secondsAt(timestampUs), .pictureCount = 1},
                                           .startS = flight()->secondsAt(timestampUs),
                                           .found = {&found}});
                    }
                }
            }
        }
        std::ranges::stable_sort(places, {}, [](const Place &place) { return place.sighting.timestampUs; });
        for (const Place &place : places) {
            sightings.push_back(place.sighting);
            located.push_back(place.found);
        }
        for (const HintPlace &place : placesOf(sightings)) {
            Hint hint{.item = {.timeS = flight()->secondsAt(place.best.timestampUs),
                               .pictureCount = place.sightingCount},
                      .startS = flight()->secondsAt(place.range.startUs)};
            const GeoPoint geo = frame.toGeo(place.best.place);
            hint.item.coordinate = {geo.latitudeDeg, geo.longitudeDeg};
            for (const std::size_t i : place.sightings)
                hint.found.push_back(located[i]);
            std::ranges::stable_sort(hint.found, std::greater{}, &Found::confidence);
            m_hints.push_back(std::move(hint));
        }
    }

    for (Hint &hint : m_hints) {
        const auto judged = std::ranges::find_if(hint.found, [](const Found *found) { return found->verdict != Unchecked; });
        hint.item.verdict = judged != hint.found.end() ? (*judged)->verdict : Unchecked;
        hint.item.percent = hint.found.front()->percent();
        ++(hint.item.verdict == Unchecked ? m_uncheckedCount : m_checkedCount);
    }
    if (!m_showChecked)
        std::erase_if(m_hints, [](const Hint &hint) { return hint.item.verdict != Unchecked; });
    std::ranges::stable_sort(m_hints, std::greater{}, [](const Hint &hint) { return hint.found.front()->confidence; });
    if (m_hints.size() > maxHints)
        m_hints.resize(maxHints);
    std::ranges::stable_sort(m_hints, {}, &Hint::startS);
    for (Hint &hint : m_hints) {
        hint.item.picture =
            QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(hint.found.front()->jpeg.toBase64());
        m_items.append(hint.item);
    }
    emit hintsChanged();
    updateMarks();
}

void HintSearch::updateDetail()
{
    constexpr double stepS = 2;
    int seenCount = 0;
    int smallCount = 0;
    if (m_video && flight() && flight()->vehicle()) {
        for (const TimelineSpan &span : m_video->spans()) {
            for (double timeS = span.startS; timeS < span.endS; timeS += stepS) {
                const auto view = m_coverage->videoViewAt(flight()->timestampAt(timeS));
                const auto center = view ? groundOf(*view, {0.5, 0.5}, m_coverage->ground()) : std::nullopt;
                const auto look = center ? lookAt(*view, *center, m_coverage->ground()) : std::nullopt;
                if (!look)
                    continue;
                ++seenCount;
                smallCount += personLengthPx(*look) < kSmallestPersonPx ? 1 : 0;
            }
        }
    }
    m_tooSmallPercent = seenCount > 0 ? int(std::lround(100.0 * smallCount / seenCount)) : 0;
}

void HintSearch::updateMarks()
{
    QList<HintMarkItem> marks;
    if (m_video && m_video->isAtCursor() && flight()) {
        for (const FlightVideo::Ready &video : m_video->readyVideos()) {
            const Searched *searched = video.path == m_video->currentPath() ? searchedOf(video) : nullptr;
            if (!searched || searched->pictures.empty())
                continue;
            const std::int64_t nowUs = std::llround((flight()->positionS() - video.startS) * 1e6);
            const auto closest = std::ranges::min_element(
                searched->pictures, {}, [nowUs](const SearchedPicture &picture) { return std::abs(picture.timeUs - nowUs); });
            if (std::abs(closest->timeUs - nowUs) > kStepUs / 2)
                continue;
            // Between two searched pictures the frame stays on the same place of the ground.
            const auto then = m_coverage->videoViewAt(videoStartUs(video) + closest->timeUs);
            const auto now = m_coverage->videoViewAt(videoStartUs(video) + nowUs);
            for (const Found &found : closest->found) {
                if (found.percent() < m_leastPercent || found.verdict == Mistake)
                    continue;
                QRectF box(QPointF(found.box.left, found.box.top), QPointF(found.box.right, found.box.bottom));
                const auto place = then ? groundOf(*then, feetOf(found.box), m_coverage->ground()) : std::nullopt;
                const auto feet = place && now ? pictureOf(*now, *place, m_coverage->ground()) : std::nullopt;
                if (feet && closest->timeUs != nowUs)
                    box.translate(feet->right - feetOf(found.box).right, feet->down - feetOf(found.box).down);
                marks.append({.box = box, .percent = found.percent(), .verdict = found.verdict});
            }
        }
    }
    if (m_marks == marks)
        return;
    m_marks = marks;
    emit marksChanged();
}

void HintSearch::load()
{
    stop();
    m_searched.clear();
    m_unsaved = false;
    m_errorText.clear();
    const QString notesPath = flight() ? FlightNotes::filePath(flight()->flightId()) : QString();
    m_filePath = notesPath.isEmpty() ? QString() : notesPath.chopped(5) + QStringLiteral(".hints.json");
    const std::optional<QJsonObject> saved = m_filePath.isEmpty() ? QJsonObject() : readJsonFile(m_filePath);
    if (!saved)
        m_errorText = tr("The hints for this flight could not be read. Search again.");
    for (const QJsonValue video : saved.value_or(QJsonObject())[QLatin1String("videos")].toArray()) {
        Searched searched{.path = video[QLatin1String("path")].toString(),
                          .bytes = video[QLatin1String("bytes")].toInteger(),
                          .model = video[QLatin1String("model")].toString(),
                          .untilUs = video[QLatin1String("untilUs")].toInteger()};
        for (const QJsonValue saidPicture : video[QLatin1String("pictures")].toArray()) {
            SearchedPicture picture{.timeUs = saidPicture[QLatin1String("timeUs")].toInteger()};
            for (const QJsonValue said : saidPicture[QLatin1String("found")].toArray()) {
                const QJsonValue box = said[QLatin1String("box")];
                picture.found.push_back(
                    {.box = {box[0].toDouble(), box[1].toDouble(), box[2].toDouble(), box[3].toDouble()},
                     .confidence = said[QLatin1String("confidence")].toDouble(),
                     .jpeg = QByteArray::fromBase64(said[QLatin1String("picture")].toString().toLatin1()),
                     .verdict = Verdict(std::clamp(said[QLatin1String("verdict")].toInt(), int(Unchecked), int(Mistake)))});
            }
            searched.pictures.push_back(std::move(picture));
        }
        m_searched.push_back(std::move(searched));
    }
    updateHints();
    requestUpdate();
}

void HintSearch::save()
{
    m_unsaved = false;
    if (m_filePath.isEmpty())
        return;
    QJsonArray videos;
    for (const Searched &searched : m_searched) {
        QJsonArray pictures;
        for (const SearchedPicture &picture : searched.pictures) {
            QJsonArray things;
            for (const Found &found : picture.found) {
                things.append(QJsonObject{
                    {QStringLiteral("box"), QJsonArray{found.box.left, found.box.top, found.box.right, found.box.bottom}},
                    {QStringLiteral("confidence"), found.confidence},
                    {QStringLiteral("picture"), QString::fromLatin1(found.jpeg.toBase64())},
                    {QStringLiteral("verdict"), int(found.verdict)}});
            }
            pictures.append(QJsonObject{{QStringLiteral("timeUs"), qint64(picture.timeUs)},
                                        {QStringLiteral("found"), things}});
        }
        videos.append(QJsonObject{{QStringLiteral("path"), searched.path},
                                  {QStringLiteral("bytes"), searched.bytes},
                                  {QStringLiteral("model"), searched.model},
                                  {QStringLiteral("untilUs"), qint64(searched.untilUs)},
                                  {QStringLiteral("pictures"), pictures}});
    }
    const QString problem =
        writeJsonFile(m_filePath, {{QStringLiteral("version"), 1}, {QStringLiteral("videos"), videos}});
    if (!problem.isEmpty())
        m_errorText = tr("The hints could not be saved: %1").arg(problem);
}
