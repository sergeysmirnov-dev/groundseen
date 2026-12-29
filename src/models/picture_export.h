// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/coverage_check.h"
#include "models/flight_video.h"

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <optional>
#include <vector>

// Saves pictures of the video as JPEG files that know where they were taken. Programs that build
// maps from photos can work with them.
class PictureExport : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightVideo *video READ video WRITE setVideo NOTIFY changed REQUIRED)
    Q_PROPERTY(CoverageCheck *coverage READ coverage WRITE setCoverage NOTIFY changed REQUIRED)

    // Between two pictures of a series.
    Q_PROPERTY(double stepM READ stepM WRITE setStepM NOTIFY changed)
    Q_PROPERTY(bool onlySite READ onlySite WRITE setOnlySite NOTIFY changed)
    // How many pictures the series will have.
    Q_PROPERTY(int count READ count NOTIFY changed)

    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged) // from 0 to 1
    // How the last series ended.
    Q_PROPERTY(QString resultText READ resultText NOTIFY runningChanged)
    Q_PROPERTY(QUrl folder READ folder NOTIFY runningChanged) // empty when nothing was saved

public:
    explicit PictureExport(QObject *parent = nullptr);
    ~PictureExport() override;

    // Suggests the settings of a series for this flight.
    Q_INVOKABLE void prepare();
    // Makes a new folder for the pictures inside the given one.
    Q_INVOKABLE void start(const QUrl &parentFolder);
    Q_INVOKABLE void stop();

    // The picture on the screen. Returns an empty string or the reason of a failure.
    Q_INVOKABLE QString saveShown(const QUrl &file) const;
    // File name to suggest for it.
    Q_INVOKABLE QString suggestedName() const;

    FlightVideo *video() const { return m_video; }
    void setVideo(FlightVideo *video);
    CoverageCheck *coverage() const { return m_coverage; }
    void setCoverage(CoverageCheck *coverage);
    double stepM() const { return m_stepM; }
    void setStepM(double stepM);
    bool onlySite() const { return m_onlySite; }
    void setOnlySite(bool onlySite);
    int count() const { return int(m_poses.size()); }

    bool isRunning() const { return m_running; }
    double progress() const;
    QString resultText() const { return m_resultText; }
    QUrl folder() const { return m_folder; }

signals:
    void changed();
    void runningChanged();
    void progressChanged();

private:
    struct Result {
        QString folder;
        int savedCount = 0;
        QString error;
    };

    bool isReady() const;
    std::optional<groundseen::TimeRange> videoRange() const;
    void update();
    void finish();

    QPointer<FlightVideo> m_video;
    QPointer<CoverageCheck> m_coverage;
    double m_stepM = 10;
    bool m_onlySite = false;
    std::vector<groundseen::PicturePose> m_poses;

    bool m_running = false;
    QString m_resultText;
    QUrl m_folder;
    QFutureWatcher<Result> m_watcher;
};
