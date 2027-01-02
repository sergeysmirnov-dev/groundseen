// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "hints/picture_tiles.h"
#include "hints/camera_path.h"
#include "hints/hint_groups.h"
#include "models/coverage_check.h"
#include "models/flight_video.h"
#include "models/hint_items.h"

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVideoFrame>
#include <QtQml/qqmlregistration.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// Looks through the videos of the open flight in the background and shows places where there may be a
// person. The operator decides about each of them. What was found is kept next to the notes of the
// flight, so nothing has to be searched twice.
class HintSearch : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightVideo *video READ video WRITE setVideo NOTIFY sourceChanged REQUIRED)
    Q_PROPERTY(CoverageCheck *coverage READ coverage WRITE setCoverage NOTIFY sourceChanged REQUIRED)

    // False when the program was built without this function.
    Q_PROPERTY(bool available READ isAvailable CONSTANT)
    // Chosen by the user. Without it the program looks for a model in its own folder.
    Q_PROPERTY(QString modelPath READ modelPath WRITE setModelPath NOTIFY modelChanged)
    Q_PROPERTY(bool modelFound READ isModelFound NOTIFY modelChanged)

    Q_PROPERTY(bool running READ isRunning NOTIFY progressChanged)
    // The part of all videos that has been searched, from 0 to 1.
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY progressChanged)
    // Looks at every picture in full size too, for smaller people. What was found before stays, together
    // with the verdicts.
    Q_PROPERTY(bool thorough READ isThorough WRITE setThorough NOTIFY progressChanged)

    // While the camera films: how far the search is behind it, in seconds. Otherwise -1.
    Q_PROPERTY(double behindS READ behindS NOTIFY progressChanged)

    // Hints that are less sure are hidden.
    Q_PROPERTY(int leastPercent READ leastPercent WRITE setLeastPercent NOTIFY leastPercentChanged)
    Q_PROPERTY(int lowestPercent READ lowestPercent CONSTANT)
    Q_PROPERTY(bool showChecked READ showChecked WRITE setShowChecked NOTIFY showCheckedChanged)
    // Hints that are close together, in the order of time, so that new groups come at the end. If there
    // are too many, only the surest.
    Q_PROPERTY(QList<HintGroupItem> groups READ groups NOTIFY hintsChanged)
    // All hints of these groups, one group after another.
    Q_PROPERTY(QList<HintItem> hints READ hints NOTIFY hintsChanged)
    Q_PROPERTY(int uncheckedCount READ uncheckedCount NOTIFY hintsChanged)
    Q_PROPERTY(int checkedCount READ checkedCount NOTIFY hintsChanged)
    // How much of the video shows people too small to be found, in percent.
    Q_PROPERTY(int tooSmallPercent READ tooSmallPercent NOTIFY hintsChanged)
    // For the picture at the time cursor.
    Q_PROPERTY(QList<HintMarkItem> marks READ marks NOTIFY marksChanged)

public:
    // What the operator says about a hint.
    enum Verdict {
        Unchecked,
        Person,
        Clue, // a thing that may belong to the person
        Mistake,
    };
    Q_ENUM(Verdict)

    static constexpr int maxGroups = 100;

    explicit HintSearch(QObject *parent = nullptr);
    ~HintSearch() override;

    // The path to keep in modelPath.
    Q_INVOKABLE static QString pathOf(const QUrl &model) { return model.toLocalFile(); }

    // Goes on where it was stopped.
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // A person and a clue become a marker of the flight. Unchecked takes the marker away again.
    Q_INVOKABLE void judge(int index, Verdict verdict);
    // The same for all unchecked hints of a group, which get one marker together. Unchecked takes back
    // what was said about the others.
    Q_INVOKABLE void judgeGroup(int group, Verdict verdict);

    FlightVideo *video() const { return m_video; }
    void setVideo(FlightVideo *video);
    CoverageCheck *coverage() const { return m_coverage; }
    void setCoverage(CoverageCheck *coverage);

    static bool isAvailable();
    QString modelPath() const { return m_modelPath; }
    void setModelPath(const QString &path);
    bool isModelFound() const { return !usedModel().isEmpty(); }

    bool isRunning() const { return !m_searchedPath.isEmpty(); }
    double progress() const;
    double behindS() const;
    QString errorText() const { return m_errorText; }
    bool isThorough() const { return m_thorough; }
    void setThorough(bool thorough);

    int leastPercent() const { return m_leastPercent; }
    void setLeastPercent(int percent);
    static int lowestPercent();
    bool showChecked() const { return m_showChecked; }
    void setShowChecked(bool show);
    QList<HintGroupItem> groups() const { return m_groups; }
    QList<HintItem> hints() const { return m_items; }
    int uncheckedCount() const { return m_uncheckedCount; }
    int checkedCount() const { return m_checkedCount; }
    int tooSmallPercent() const { return m_tooSmallPercent; }
    QList<HintMarkItem> marks() const { return m_marks; }

signals:
    void sourceChanged();
    void modelChanged();
    void progressChanged();
    void leastPercentChanged();
    void showCheckedChanged();
    void hintsChanged();
    void marksChanged();

private:
    struct Found {
        groundseen::PictureBox box; // each side of the picture is 1
        double confidence = 0;
        QByteArray jpeg; // a small cut-out
        Verdict verdict = Unchecked;

        int percent() const;
    };
    struct SearchedPicture {
        std::int64_t timeUs = 0; // from the beginning of the video
        std::vector<Found> found;
    };
    // What is known about one video.
    struct Searched {
        QString path;
        qint64 bytes = 0; // another file under the same name has to be searched again
        QString model;
        // Everything before has been searched, at the usual pace and thoroughly.
        std::int64_t untilUs = 0;
        std::int64_t thoroughUntilUs = 0;
        std::vector<SearchedPicture> pictures; // only those with something in them
        std::vector<groundseen::Look> looks; // every picture that was searched, in the order of time
        // The camera still films.
        bool growing = false;
        std::vector<std::int64_t> skippedUs; // left for later, because the computer could not keep up
    };
    // The worker sends one for every picture.
    struct Step {
        SearchedPicture picture;
        std::optional<groundseen::Look> look; // empty when it is known already
        std::int64_t untilUs = 0;
        bool thorough = false;
        QString error;
    };
    struct Hint {
        HintItem item;
        groundseen::HintSpot spot;
        groundseen::PictureBox firstBox; // in its first picture
        std::vector<Found *> found; // the surest first
    };
    // One place in the pictures of the videos, also when it is not on the list.
    struct Seen {
        const Searched *searched = nullptr;
        std::int64_t timeUs = 0; // from the beginning of the video
        const Found *found = nullptr;
        std::optional<groundseen::GroundPoint> place;
        std::size_t hint = 0; // number of the person on the map
        Verdict verdict = Unchecked;
    };
    // One person as the pictures of one video show it, whatever the telemetry says.
    using Track = std::vector<Seen>;

    FlightReplay *flight() const;
    QString usedModel() const;
    std::int64_t videoStartUs(const FlightVideo::Ready &video) const;
    static bool isSame(const Searched &searched, const FlightVideo::Ready &video);
    Searched *searchedOf(const FlightVideo::Ready &video);
    const Searched *searchedOf(const FlightVideo::Ready &video) const;
    bool isUpToDate(const Searched &searched) const;
    std::int64_t searchedUs(const FlightVideo::Ready &video) const;
    std::vector<std::int64_t> timesOf(const FlightVideo::Ready &video, std::int64_t fromUs, std::int64_t untilUs) const;

    void followNotes();
    void followFlight();
    void requestUpdate();
    void load();
    void save();
    static void addPicture(Searched &searched, const SearchedPicture &picture);
    // Between two searched pictures the camera moves evenly. Empty when they show different places.
    static std::optional<groundseen::Look> lookAt(const std::vector<groundseen::Look> &looks, std::int64_t timeUs);
    // How far the ground has moved in the picture from one time to another, in widths of a picture.
    static std::optional<groundseen::PicturePlace> groundShift(const std::vector<groundseen::Look> &looks,
                                                               std::int64_t fromUs, std::int64_t toUs);
    static bool showOtherPlaces(const std::vector<groundseen::Look> &looks, std::int64_t fromUs, std::int64_t toUs);
    void followCamera(const QVideoFrame &picture, double timeS);
    void followLiveId();
    void endRecordings();
    void searchNext();
    // With a picture there is only one time, and nothing is read from the file.
    void search(const FlightVideo::Ready &video, std::vector<std::int64_t> times, std::int64_t untilUs,
                const QVideoFrame &picture = {});
    void takeSteps(int begin, int end);
    QGeoCoordinate markerPlaceOf(const HintItem &hint) const;
    std::optional<qsizetype> markerOf(const HintItem &hint) const;
    void addMarker(const std::vector<Hint *> &hints, Verdict verdict);
    void judge(const std::vector<Hint *> &hints, Verdict verdict);
    void finishVideo();
    void updateHints();
    void groupHints();
    void updateDetail();
    void updateMarks();

    QPointer<FlightVideo> m_video;
    QPointer<CoverageCheck> m_coverage;
    QString m_modelPath;
    QString m_errorText;
    int m_leastPercent = 30;
    bool m_showChecked = false;
    bool m_thorough = false;

    std::vector<Searched> m_searched;
    QString m_filePath; // of the flight that the results belong to
    bool m_unsaved = false;
    bool m_updatePending = false; // waits for the event loop, so that several changes count as one
    std::vector<Hint> m_hints;
    std::vector<Track> m_tracks;
    QList<HintItem> m_items;
    QList<HintGroupItem> m_groups;
    int m_uncheckedCount = 0;
    int m_checkedCount = 0;
    int m_tooSmallPercent = 0;
    QList<HintMarkItem> m_marks;

    QString m_searchedPath; // of the video that is being searched, empty when there is none
    bool m_waiting = false; // for more of a video that is still being recorded
    QFutureWatcher<Step> m_watcher;
    // Loading a model takes longer than using it, so parts of one search share it.
    struct Tools;
    std::shared_ptr<Tools> m_tools;

    // The newest one. The file has it only a second later.
    QVideoFrame m_livePicture;
    std::int64_t m_livePictureUs = -1; // in the recording
    // The search is still a little late. Until then the frames move together with the live picture.
    std::shared_ptr<groundseen::CameraPath> m_cameraPath;
    std::vector<groundseen::Look> m_liveLooks; // of the last seconds
    QString m_livePath; // of the recording that they belong to
    QFutureWatcher<groundseen::Look> m_lookWatcher;
    bool m_measuring = false; // one picture at a time, the others are left out
};
