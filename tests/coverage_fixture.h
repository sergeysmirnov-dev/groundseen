// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "log_copy.h"
#include "models/coverage_check.h"

#include <QDir>
#include <QStandardPaths>
#include <QTest>

#include <algorithm>
#include <cmath>

// What the tests of the coverage check have in common.

inline const QString kSurveyFlight = QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog");

// Places are given in metres from the takeoff point, like in tools/flight_sim.py.
inline QGeoCoordinate place(double eastM, double northM)
{
    const double metersPerDegree = 111'320;
    return QGeoCoordinate(-35.3633 + northM / metersPerDegree,
                          149.1652 + eastM / (metersPerDegree * std::cos(qDegreesToRadians(-35.3633))));
}

inline const QList<QGeoCoordinate> kSite{place(-200, -90), place(200, -90), place(200, 80), place(-200, 80)};

struct Check {
    FlightReplay flight;
    FlightNotes notes;
    CoverageCheck coverage;

    Check()
    {
        notes.setFlight(&flight);
        coverage.setNotes(&notes);
    }

    bool open(const QString &path)
    {
        flight.open(QUrl::fromLocalFile(path));
        return QTest::qWaitFor([this] { return !flight.isLoading(); }) && wait();
    }

    bool wait()
    {
        return QTest::qWaitFor([this] { return !coverage.isBusy(); }, 20'000);
    }
};

// The survey flight without everything the camera reported.
inline bool writeLogWithoutCamera(const QString &path)
{
    return copyLog(kSurveyFlight, path, [](std::vector<groundseen::ReceivedMessage> &messages) {
        std::erase_if(messages, [](const groundseen::ReceivedMessage &received) {
            return received.message.msgid == MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS
                || received.message.msgid == MAVLINK_MSG_ID_CAMERA_FOV_STATUS;
        });
    });
}

// Two builds may run the same test at once and must not share a folder with notes.
inline void useOwnFolder(const QString &testName)
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName(
        testName + QLatin1Char('-') + QDir(QCoreApplication::applicationDirPath()).dirName());
}

inline void removeOwnFolder()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

inline bool removeNotes()
{
    QDir folder(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/flights");
    return std::ranges::all_of(folder.entryList(QDir::Files),
                               [&folder](const QString &name) { return folder.remove(name); });
}
