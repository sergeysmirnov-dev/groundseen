// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/recording_space.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class TestRecordingSpace : public QObject
{
    Q_OBJECT

private slots:
    void warnsInTime_data();
    void warnsInTime();
    void countsTheRecordings();
    void knowsTheDiskBeforeTheFirstRecording();
};

void TestRecordingSpace::warnsInTime_data()
{
    QTest::addColumn<double>("freeGb");
    QTest::addColumn<int>("minutesLeft");
    QTest::addColumn<RecordingSpace::State>("state");
    QTest::newRow("hours are left") << 50.0 << 1000 << RecordingSpace::Enough;
    QTest::newRow("29 minutes are left") << 20.0 << 29 << RecordingSpace::Low;
    QTest::newRow("a small camera on a small disk") << 3.0 << 60 << RecordingSpace::Enough;
    QTest::newRow("nothing is recorded yet") << 3.0 << -1 << RecordingSpace::Low;
    QTest::newRow("enough without a recording") << 10.0 << -1 << RecordingSpace::Enough;
    QTest::newRow("full") << 1.9 << 0 << RecordingSpace::Full;
}

void TestRecordingSpace::warnsInTime()
{
    QFETCH(double, freeGb);
    QFETCH(int, minutesLeft);
    QTEST(RecordingSpace::stateOf(qint64(freeGb * 1e9), minutesLeft), "state");
}

void TestRecordingSpace::countsTheRecordings()
{
    QTemporaryDir folder;
    for (const QString &name : {"flight.ts", "flight.tlog", "notes.txt"}) {
        QFile file(folder.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(QByteArray(100'000, 'a')), 100'000);
    }
    RecordingSpace space;
    space.setFolder(folder.path());
    QCOMPARE(space.usedGb(), 0.0002);
    QVERIFY(space.freeGb() > 0);
    QCOMPARE(space.minutesLeft(), -1);
}

void TestRecordingSpace::knowsTheDiskBeforeTheFirstRecording()
{
    QTemporaryDir folder;
    RecordingSpace space;
    space.setFolder(folder.filePath("not/yet"));
    QVERIFY(space.freeGb() > 0);
    QCOMPARE(space.usedGb(), 0.0);
}

QTEST_GUILESS_MAIN(TestRecordingSpace)
#include "tst_recording_space.moc"
