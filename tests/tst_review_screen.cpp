// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QDir>
#include <QObject>
#include <QStandardPaths>
#include <QtQuickTest>

// Keeps the notes of the user away from the tests.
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

    void cleanupTestCase()
    {
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
    }
};

// Runs the QML tests from the ui folder.
QUICK_TEST_MAIN_WITH_SETUP(review_screen, TestSetup)

#include "tst_review_screen.moc"
