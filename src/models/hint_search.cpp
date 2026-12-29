// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/hint_search.h"

#include "hints/hint_places.h"
#include "hints/look_times.h"
#include "hints/person_finder.h"
#include "hints/picture_shift.h"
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

// The frame of a finding stays on its place for this long before and after the picture.
constexpr std::int64_t kMarkUs = 1'000'000;
// Without telemetry the ground is followed only roughly.
constexpr std::int64_t kRoughMarkUs = 500'000;
// Between two pictures of one person this close the frame moves evenly.
constexpr std::int64_t kMarkPauseUs = 3'000'000;
// Between two pictures that show different places. Nobody walks that far.
constexpr double kOtherPlace = 100;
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
    if (!searched || !isUpToDate(*searched))
        return 0;
    return std::min(m_thorough ? searched->thoroughUntilUs : searched->untilUs, video.index->durationUs);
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

    const std::int64_t videoUs = videoStartUs(*next);
    std::vector<std::int64_t> times = lookTimes(
        next->index->durationUs,
        [this, videoUs](std::int64_t timeUs) { return m_coverage->videoViewAt(videoUs + timeUs); }, m_coverage->ground());
    std::erase_if(times, [fromUs = searchedUs(*next)](std::int64_t timeUs) { return timeUs < fromUs; });
    Searched &searched = *searchedOf(*next);
    if (times.empty()) {
        (m_thorough ? searched.thoroughUntilUs : searched.untilUs) = next->index->durationUs;
        searchNext();
        return;
    }

    auto promise = std::make_shared<QPromise<Step>>();
    m_watcher.setFuture(promise->future());
    // Leaves half of the computer to the operator.
    const int threadCount = std::clamp(QThread::idealThreadCount() / 2, 1, 4);
    QThreadPool::globalInstance()->start([promise, model, threadCount, path = next->path, index = next->index,
                                          times = std::move(times), thorough = m_thorough,
                                          usualUntilUs = searched.untilUs,
                                          last = searched.looks.empty() ? std::nullopt : std::optional(searched.looks.back())]() mutable {
        promise->start();
        PersonFinder finder(model.toStdWString(), threadCount);
        video::VideoFile file(path, index);
        QString error = file.errorText();
        if (!finder.errorText().empty())
            error = tr("The model cannot be used: %1").arg(QString::fromStdString(finder.errorText()));
        SmallPicture before;
        for (std::size_t i = 0; i < times.size() && error.isEmpty() && !promise->isCanceled(); ++i) {
            // The exact time of the picture: there it can be found again.
            std::int64_t timeUs = times[i];
            const QImage image = rgbPictureAt(file, timeUs);
            if (image.isNull()) {
                error = tr("The video is damaged.");
                break;
            }
            Step step{.picture = {.timeUs = timeUs},
                      .untilUs = i + 1 < times.size() ? times[i + 1] : index->durationUs,
                      .thorough = thorough};

            if (!last || timeUs > last->timeUs) {
                if (last && before.gray.empty()) {
                    std::int64_t beforeUs = last->timeUs;
                    before = smallPictureOf(dataOf(rgbPictureAt(file, beforeUs)));
                }
                SmallPicture now = smallPictureOf(dataOf(image));
                Look look{.timeUs = timeUs};
                if (last) {
                    // When the ground goes to the left, the camera goes to the right.
                    const auto shift = shiftBetween(before, now);
                    look.right = last->right + (shift ? -shift->right : kOtherPlace);
                    look.down = last->down - (shift ? shift->down : 0);
                }
                before = std::move(now);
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

// The thorough search adds to what is known about a picture. The verdicts stay.
void HintSearch::addPicture(Searched &searched, const SearchedPicture &picture)
{
    const auto known = std::ranges::find(searched.pictures, picture.timeUs, &SearchedPicture::timeUs);
    if (known == searched.pictures.end()) {
        searched.pictures.push_back(picture);
        return;
    }
    for (const Found &found : picture.found) {
        const auto same = std::ranges::find_if(
            known->found, [&found](const Found &old) { return isSameThing(old.box, found.box); });
        if (same == known->found.end()) {
            known->found.push_back(found);
        } else if (found.confidence > same->confidence) {
            const Verdict verdict = same->verdict;
            *same = found;
            same->verdict = verdict;
        }
    }
}

HintSearch::Look HintSearch::lookAt(const Searched &searched, std::int64_t timeUs)
{
    const auto next = std::ranges::lower_bound(searched.looks, timeUs, {}, &Look::timeUs);
    if (next == searched.looks.end())
        return searched.looks.empty() ? Look{} : searched.looks.back();
    if (next->timeUs == timeUs || next == searched.looks.begin())
        return *next;
    const Look &last = *std::prev(next);
    const double part = double(timeUs - last.timeUs) / double(next->timeUs - last.timeUs);
    if (std::abs(next->right - last.right) >= kOtherPlace)
        return part < 0.5 ? last : *next;
    return {timeUs, std::lerp(last.right, next->right, part), std::lerp(last.down, next->down, part)};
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
        searched->untilUs = std::max(searched->untilUs, step.untilUs);
        if (step.thorough)
            searched->thoroughUntilUs = step.untilUs;
        if (step.look)
            searched->looks.push_back(*step.look);
        if (!step.picture.found.empty()) {
            addPicture(*searched, step.picture);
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

    // The camera angle may be unknown, but the drone was not far away. A video without telemetry has no
    // place at all, so there the verdict is only in the list.
    QGeoCoordinate coordinate = item.coordinate;
    if (!coordinate.isValid()) {
        const PositionSample *drone = flight()->vehicle()->positions.latestAt(flight()->timestampAt(item.timeS));
        if (drone)
            coordinate = {drone->latitudeDeg, drone->longitudeDeg};
    }
    const QList<MarkerItem> markers = notes.markers();
    const auto old = std::ranges::find_if(markers, [&](const MarkerItem &marker) {
        return coordinate.isValid() && std::abs(marker.timeS - item.timeS) < 1e-6 && marker.coordinate == coordinate;
    });
    if (old != markers.end())
        notes.removeMarker(int(old - markers.begin()));
    if ((verdict == Person || verdict == Clue) && coordinate.isValid()) {
        QString note = tr("Found in the video, %1%").arg(item.percent);
        if (!item.coordinate.isValid())
            note += ' ' + tr("This is the place of the drone: the direction of the camera is unknown.");
        notes.addMarker(coordinate, item.timeS, verdict == Person ? tr("Possibly a person") : tr("A clue"), note,
                        verdict == Person ? FlightNotes::Person : FlightNotes::Clue);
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
    m_tracks.clear();
    m_items.clear();
    m_uncheckedCount = 0;
    m_checkedCount = 0;

    if (m_video && flight() && flight()->vehicle()) {
        struct Picture {
            std::int64_t timestampUs = 0;
            Found *found = nullptr;
            Seen seen;
        };
        const auto addHint = [this](const std::vector<Picture> &pictures, const std::vector<std::size_t> &person) {
            Hint hint{.startS = flight()->secondsAt(pictures[person.front()].timestampUs)};
            const Picture *best = nullptr;
            Track track;
            for (const std::size_t i : person) {
                const Picture &picture = pictures[i];
                if (!best || picture.found->confidence > best->found->confidence)
                    best = &picture;
                hint.found.push_back(picture.found);
                track.seen.push_back(picture.seen);
                if (picture.found->verdict != Unchecked)
                    track.verdict = picture.found->verdict;
            }
            hint.item.timeS = flight()->secondsAt(best->timestampUs);
            hint.item.pictureCount = int(person.size());
            if (best->seen.place) {
                const GeoPoint geo = m_coverage->flightFrame().toGeo(*best->seen.place);
                hint.item.coordinate = {geo.latitudeDeg, geo.longitudeDeg};
            }
            std::ranges::stable_sort(hint.found, std::greater{}, &Found::confidence);
            m_tracks.push_back(std::move(track));
            m_hints.push_back(std::move(hint));
        };

        std::vector<Picture> onGround;
        for (const FlightVideo::Ready &video : m_video->readyVideos()) {
            Searched *searched = searchedOf(video);
            if (!searched)
                continue;
            std::ranges::sort(searched->pictures, {}, &SearchedPicture::timeUs);
            const double heightPart = double(video.index->pictureSize.height()) / std::max(video.index->pictureSize.width(), 1);
            std::vector<Picture> withoutPlace;
            std::vector<StripSighting> strip;
            for (SearchedPicture &picture : searched->pictures) {
                const std::int64_t timestampUs = videoStartUs(video) + picture.timeUs;
                const auto view = m_coverage->videoViewAt(timestampUs);
                const Look look = lookAt(*searched, picture.timeUs);
                for (Found &found : picture.found) {
                    if (found.percent() < m_leastPercent)
                        continue;
                    const auto ground = view ? groundOf(*view, feetOf(found.box), m_coverage->ground()) : std::nullopt;
                    const Picture seen{.timestampUs = timestampUs,
                                       .found = &found,
                                       .seen = {.searched = searched, .timeUs = picture.timeUs, .found = &found, .place = ground}};
                    if (ground) {
                        onGround.push_back(seen);
                        continue;
                    }
                    withoutPlace.push_back(seen);
                    strip.push_back({.timeUs = picture.timeUs,
                                     .box = {look.right + found.box.left, look.down + found.box.top * heightPart,
                                             look.right + found.box.right, look.down + found.box.bottom * heightPart}});
                }
            }
            for (const std::vector<std::size_t> &person : peopleOnStrip(strip))
                addHint(withoutPlace, person);
        }
        std::ranges::stable_sort(onGround, {}, &Picture::timestampUs);
        std::vector<Sighting> sightings;
        for (const Picture &picture : onGround) {
            sightings.push_back({.timestampUs = picture.timestampUs,
                                 .finding = {.box = picture.found->box, .confidence = picture.found->confidence},
                                 .place = *picture.seen.place});
        }
        for (const HintPlace &place : placesOf(sightings))
            addHint(onGround, place.sightings);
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
                const auto personPx = view ? longestPersonPx(*view, m_coverage->ground()) : std::nullopt;
                if (!personPx)
                    continue;
                ++seenCount;
                smallCount += *personPx < kSmallestPersonPx ? 1 : 0;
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
            if (!searched)
                continue;
            const std::int64_t nowUs = std::llround((flight()->positionS() - video.startS) * 1e6);
            const auto now = m_coverage->videoViewAt(videoStartUs(video) + nowUs);
            // Without telemetry the frame lies on the strip of pictures and stays there while the camera moves.
            const double heightPart = double(video.index->pictureSize.height()) / std::max(video.index->pictureSize.width(), 1);
            const Look cameraNow = lookAt(*searched, nowUs);
            const auto boxNow = [&](const Seen &seen) {
                const Look look = lookAt(*searched, seen.timeUs);
                return moved(seen.found->box, look.right - cameraNow.right, (look.down - cameraNow.down) / heightPart);
            };
            for (const Track &track : m_tracks) {
                // The pictures of this video around this moment.
                const Seen *before = nullptr;
                const Seen *after = nullptr;
                for (const Seen &seen : track.seen) {
                    if (seen.searched != searched)
                        continue;
                    if (seen.timeUs < nowUs)
                        before = &seen;
                    else if (!after)
                        after = &seen;
                }
                const Seen *closest = !after || (before && nowUs - before->timeUs < after->timeUs - nowUs) ? before : after;
                if (track.verdict == Mistake || !closest)
                    continue;
                const std::int64_t awayUs = std::abs(closest->timeUs - nowUs);
                PictureBox found = closest->found->box;
                if (closest->place) {
                    if (awayUs > kMarkUs)
                        continue;
                    // Between two searched pictures the frame stays on the same place of the ground.
                    const auto feet = now ? pictureOf(*now, *closest->place, m_coverage->ground()) : std::nullopt;
                    if (awayUs > 0 && !feet)
                        continue; // out of the picture
                    if (awayUs > 0) {
                        const PicturePlace old = feetOf(found);
                        found = moved(found, feet->right - old.right, feet->down - old.down);
                    }
                } else if (before && after && after->timeUs - before->timeUs <= kMarkPauseUs) {
                    found = between(boxNow(*before), boxNow(*after),
                                    double(nowUs - before->timeUs) / double(after->timeUs - before->timeUs));
                } else if (awayUs > kRoughMarkUs) {
                    continue;
                } else {
                    found = boxNow(*closest);
                }
                if (found.right <= 0 || found.left >= 1 || found.bottom <= 0 || found.top >= 1)
                    continue;
                const QRectF box(QPointF(found.left, found.top), QPointF(found.right, found.bottom));
                marks.append({.box = box, .percent = closest->found->percent(), .verdict = track.verdict});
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
                          .untilUs = video[QLatin1String("untilUs")].toInteger(),
                          .thoroughUntilUs = video[QLatin1String("thoroughUntilUs")].toInteger()};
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
        for (const QJsonValue look : video[QLatin1String("looks")].toArray())
            searched.looks.push_back({look[0].toInteger(), look[1].toDouble(), look[2].toDouble()});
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
        QJsonArray looks;
        for (const Look &look : searched.looks)
            looks.append(QJsonArray{qint64(look.timeUs), look.right, look.down});
        videos.append(QJsonObject{{QStringLiteral("path"), searched.path},
                                  {QStringLiteral("bytes"), searched.bytes},
                                  {QStringLiteral("model"), searched.model},
                                  {QStringLiteral("untilUs"), qint64(searched.untilUs)},
                                  {QStringLiteral("thoroughUntilUs"), qint64(searched.thoroughUntilUs)},
                                  {QStringLiteral("looks"), looks},
                                  {QStringLiteral("pictures"), pictures}});
    }
    const QString problem =
        writeJsonFile(m_filePath, {{QStringLiteral("version"), 1}, {QStringLiteral("videos"), videos}});
    if (!problem.isEmpty())
        m_errorText = tr("The hints could not be saved: %1").arg(problem);
}
