// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "camera_stand_in.h"
#include "fake_drone.h"
#include "live_flight.h"
#include "log_copy.h"
#include "models/flight_video.h"
#include "video_fixture.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtQuickTest>

#include <optional>

// Keeps the notes of the user away from the tests and plays the drone.
class TestSetup : public QObject
{
    Q_OBJECT

public slots:
    void applicationAvailable()
    {
        QStandardPaths::setTestModeEnabled(true);
        // Two builds may run the same test at once and must not share a folder.
        QCoreApplication::setApplicationName(
            QStringLiteral("TestReviewScreen-") + QDir(QCoreApplication::applicationDirPath()).dirName());
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(QStringLiteral("drone"), this);
    }

    // Sends the survey flight to the replay, as if it were in the air now.
    void startFlight(FlightReplay *replay)
    {
        m_flight.emplace(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog"));
        replay->startLive();
    }
    void flyUntil(FlightReplay *replay, double timeS) { m_flight->sendUntil(*replay, timeS); }

    // The survey flight with photos instead of a video.
    QUrl photoFlight()
    {
        const QString path = m_folder.filePath(QStringLiteral("photos.tlog"));
        copyLog(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog"), path,
                [](std::vector<groundseen::ReceivedMessage> &messages) { addPhotos(messages, 5); });
        return QUrl::fromLocalFile(path);
    }

    // Eight seconds of the survey flight.
    QUrl surveyVideo(int startS = 300)
    {
        const QString path = m_folder.filePath(QStringLiteral("survey_%1.ts").arg(startS));
        // The first message of the log comes a millisecond after the full minute.
        const std::int64_t startUs = 1'778'581'800'000'000 + startS * 1'000'000LL + 2'000;
        return QFile::exists(path) || writeFlightVideo(path, startUs, 8) ? QUrl::fromLocalFile(path) : QUrl();
    }

    void watchAll(FlightVideo *video)
    {
        const double lengthS = video->endS() - video->startS();
        video->notes()->addWatched(video->currentPath(), video->startS(), {0, std::int64_t(lengthS * 1e6)});
    }

    // Stands in for the model that finds people: it finds red squares.
    QUrl redFinder() const { return QUrl::fromLocalFile(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/red_finder.onnx")); }

    // Four seconds of the survey flight. In the third one there is a red square on the ground.
    QUrl videoWithSquares(int count)
    {
        const QString path = m_folder.filePath(QStringLiteral("squares%1.ts").arg(count));
        const VideoWriter::Settings settings{.withKlv = true};
        VideoWriter writer(path, settings);
        for (int number = 0; number < 4 * settings.framesPerSecond; ++number) {
            const double timeS = double(number) / settings.framesPerSecond;
            if (number % 5 == 0)
                writer.addKlv(klvPacketOf(telemetryAt(1'778'581'800'000'000 + 300'000'000LL + 2'000, timeS)));
            QImage picture(settings.size, QImage::Format_RGB32);
            picture.fill(QColor(90, 120, 70));
            for (int i = 0; i < count && number / settings.framesPerSecond == 2; ++i)
                QPainter(&picture).fillRect(96 + i % 3 * 48, 48 + i / 3 * 48, 48, 48, Qt::red);
            writer.addPicture(picture);
        }
        return QUrl::fromLocalFile(path);
    }

    // Two seconds, and nothing says where they were filmed.
    QUrl silentVideo()
    {
        const QString path = m_folder.filePath(QStringLiteral("silent.mp4"));
        return QFile::exists(path) || writeNumberedVideo(path, {}, 40) ? QUrl::fromLocalFile(path) : QUrl();
    }

    // The same flight on the next day.
    QUrl nextFlight()
    {
        const QString path = m_folder.filePath(QStringLiteral("next_day.tlog"));
        copyLog(QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog"), path,
                [](std::vector<groundseen::ReceivedMessage> &messages) {
                    for (groundseen::ReceivedMessage &received : messages)
                        received.timestampUs += 24 * 3600 * std::int64_t(1'000'000);
                });
        return QUrl::fromLocalFile(path);
    }

    // A copter that hovers and answers commands.
    void hover(int port)
    {
        m_hovering.emplace();
        m_hovering->stationPort = quint16(port);
        m_hovering->armed = true;
        m_hovering->heightM = 30;
        m_hovering->mode = COPTER_MODE_AUTO;
        m_hovering->obeysModes = true;
    }

    // A copter that waits on the ground.
    void stand(int port)
    {
        hover(port);
        m_hovering->armed = false;
        m_hovering->heightM = 0;
        m_hovering->mode = COPTER_MODE_STABILIZE;
    }
    void giveCamera(double viewAngleDeg)
    {
        m_hovering->hasGimbal = true;
        m_hovering->viewAngleDeg = viewAngleDeg;
        m_hovering->reportsZoom = false;
    }
    double zoomDirection() const { return m_hovering->zoomDirection; }
    bool wasTold(int command) const { return m_hovering->commands.contains(command); }

    // The key next to Tab and Q with the Russian alphabet turned on.
    void pressCyrillicW(QQuickItem *item, bool pressed)
    {
#ifdef Q_OS_WIN
        constexpr quint32 scanCode = 17;
#else
        constexpr quint32 scanCode = 25;
#endif
        QKeyEvent event(pressed ? QEvent::KeyPress : QEvent::KeyRelease, 0x426, Qt::NoModifier, scanCode, 0, 0,
                        QStringLiteral("ц"));
        QCoreApplication::sendEvent(item->window(), &event);
    }

    // Films for eight seconds. The address is empty when it cannot.
    QString turnCameraOn()
    {
        const QUrl video = surveyVideo();
        if (video.isEmpty())
            return {};
        m_camera.emplace(video.toLocalFile(), 8);
        return m_camera->address();
    }
    void silenceCamera(bool silent) { m_camera->silent = silent; }
    void turnCameraOff() { m_camera.reset(); }

    void land() { m_hovering.reset(); }
    int freePort() const { return groundseen::freePort(); }
    QString logFolder() const { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation); }
    int speedCount() const { return int(m_hovering->speeds.size()); }
    QVariantMap lastSpeeds() const
    {
        if (m_hovering->speeds.isEmpty())
            return {};
        const groundseen::Speeds &speeds = m_hovering->speeds.last();
        return {{QStringLiteral("forward"), speeds.forwardMps}, {QStringLiteral("right"), speeds.rightMps},
                {QStringLiteral("up"), speeds.upMps}, {QStringLiteral("turn"), speeds.turnDegPerS}};
    }

    void cleanupTestCase()
    {
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
    }

private:
    QTemporaryDir m_folder;
    std::optional<LiveFlight> m_flight;
    std::optional<groundseen::FakeDrone> m_hovering;
    std::optional<CameraStandIn> m_camera;
};

// Runs the QML tests from the ui folder.
QUICK_TEST_MAIN_WITH_SETUP(review_screen, TestSetup)

#include "tst_review_screen.moc"
