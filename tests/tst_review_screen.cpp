// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "live_flight.h"

#include <QCoreApplication>
#include <QDir>
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QStandardPaths>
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

    void cleanupTestCase()
    {
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
    }

private:
    std::optional<LiveFlight> m_flight;
};

// Runs the QML tests from the ui folder.
QUICK_TEST_MAIN_WITH_SETUP(review_screen, TestSetup)

#include "tst_review_screen.moc"
