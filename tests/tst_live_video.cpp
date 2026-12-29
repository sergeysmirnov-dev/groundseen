// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "camera_stand_in.h"
#include "video/live_video.h"
#include "video/video_file.h"
#include "video_fixture.h"

#include <QDateTime>
#include <QTemporaryDir>
#include <QTest>

#include <vector>

using namespace video;

namespace {

constexpr int kPictureCount = 100; // 4 seconds
constexpr double kPictureS = 0.04;

struct Watcher {
    LiveVideo live;
    std::vector<std::pair<int, double>> pictures;    // its number and time
    std::vector<LiveVideo::Recording> recordings;    // the last state of each file

    Watcher(const QString &address, const QString &folder)
    {
        live.setProperty("address", address);
        live.setProperty("folder", folder);
        QObject::connect(&live, &LiveVideo::pictureReceived, [this](const QVideoFrame &picture, double timeS) {
            pictures.emplace_back(numberOf(picture.toImage()), timeS);
        });
        QObject::connect(&live, &LiveVideo::recordingChanged, [this](const LiveVideo::Recording &recording) {
            if (recordings.empty() || recordings.back().path != recording.path)
                recordings.push_back(recording);
            recordings.back() = recording;
        });
    }
};

} // namespace

class TestLiveVideo : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void showsAndRecords();
    void recordingCanBeWatchedWhileItGrows();
    void connectsAgain();
    void stopsAtOnce();
    void explainsProblems();

private:
    QString recordings() const { return m_folder.filePath(QString::fromLatin1(QTest::currentTestFunction())); }

    QTemporaryDir m_folder;
    QString m_path;
};

void TestLiveVideo::initTestCase()
{
    m_path = m_folder.filePath("camera.ts");
    QVERIFY(writeNumberedVideo(m_path, {.withKlv = true}, kPictureCount));
}

void TestLiveVideo::showsAndRecords()
{
    CameraStandIn camera(m_path, 4);
    Watcher watcher(camera.address(), recordings());
    const std::int64_t beforeUs = QDateTime::currentMSecsSinceEpoch() * 1000;
    watcher.live.start();
    QCOMPARE(watcher.live.state(), LiveVideo::Connecting);
    QTRY_COMPARE(watcher.live.state(), LiveVideo::Playing);
    QTRY_VERIFY_WITH_TIMEOUT(!watcher.recordings.empty() && watcher.recordings.back().finished, 8000);
    watcher.live.stop();
    QCOMPARE(watcher.live.state(), LiveVideo::Off);

    // Every picture has the time that it has in the file.
    QVERIFY(watcher.pictures.size() > kPictureCount / 2);
    for (const auto &[number, timeS] : watcher.pictures)
        QVERIFY(std::abs(number * kPictureS - timeS) < 0.002);

    const LiveVideo::Recording &recording = watcher.recordings.front();
    QVERIFY(std::abs(recording.startUs - beforeUs) < 1'500'000);
    const auto read = readVideoIndex(recording.path);
    QCOMPARE(read->errorText, QString());
    QCOMPARE(recording.index->pictureSize, read->pictureSize);
    QCOMPARE(recording.index->keyFrames.size(), read->keyFrames.size());
    QCOMPARE(recording.index->klvPackets.size(), read->klvPackets.size());
    for (std::size_t i = 0; i < read->klvPackets.size(); ++i) {
        QCOMPARE(recording.index->klvPackets[i].bytes, read->klvPackets[i].bytes);
        QVERIFY(std::abs(recording.index->klvPackets[i].timeUs - read->klvPackets[i].timeUs) < 1000);
    }
    // The table made while recording leads to the same pictures as the one read afterwards.
    VideoFile written(recording.path, recording.index);
    VideoFile file(recording.path, read);
    for (int number = kPictureCount - 5; number >= 0; number -= 7) {
        const std::int64_t timeUs = number * 40'000 + 20'000;
        QCOMPARE(numberOf(file.pictureAt(timeUs)->frame.toImage()), number);
        QCOMPARE(numberOf(written.pictureAt(timeUs)->frame.toImage()), number);
    }
}

void TestLiveVideo::recordingCanBeWatchedWhileItGrows()
{
    CameraStandIn camera(m_path, 4);
    Watcher watcher(camera.address(), recordings());
    watcher.live.start();
    const auto recordedS = [&] {
        return watcher.recordings.empty() ? 0.0 : double(watcher.recordings.back().index->durationUs) / 1e6;
    };
    QTRY_VERIFY(recordedS() > 1.2);
    VideoFile file(watcher.recordings.back().path, watcher.recordings.back().index);
    QCOMPARE(file.errorText(), QString());
    for (const int number : {25, 3, 20})
        QCOMPARE(numberOf(file.pictureAt(number * 40'000 + 20'000)->frame.toImage()), number);
    // To the very end of what is there, and then on.
    QVERIFY(file.pictureAt(60'000'000));
    QTRY_VERIFY(recordedS() > 2.6);
    file.setIndex(watcher.recordings.back().index);
    for (const int number : {60, 61, 10, 50})
        QCOMPARE(numberOf(file.pictureAt(number * 40'000 + 20'000)->frame.toImage()), number);
}

void TestLiveVideo::connectsAgain()
{
    CameraStandIn camera(m_path, 4);
    Watcher watcher(camera.address(), recordings());
    watcher.live.start();
    QTRY_VERIFY(watcher.pictures.size() > 10);
    camera.hangUp();
    QTRY_COMPARE(watcher.live.state(), LiveVideo::Waiting);
    QVERIFY(!watcher.live.errorText().isEmpty());
    QVERIFY(!watcher.live.isFrozen());
    QTRY_VERIFY(watcher.live.isFrozen());
    QTRY_COMPARE(watcher.live.state(), LiveVideo::Playing);
    QTRY_VERIFY(!watcher.live.isFrozen());
    QCOMPARE(watcher.live.errorText(), QString());
    QCOMPARE(camera.connectionCount, 2);
    QTRY_COMPARE(watcher.recordings.size(), 2u);
    QVERIFY(watcher.recordings.front().finished);
    QVERIFY(watcher.recordings.back().startUs > watcher.recordings.front().startUs + 2'000'000);
}

void TestLiveVideo::stopsAtOnce()
{
    CameraStandIn camera(m_path, 4);
    camera.silent = true;
    QElapsedTimer timer;
    {
        Watcher watcher(camera.address(), recordings());
        watcher.live.start();
        QTRY_COMPARE(camera.connectionCount, 1);
        QTest::qWait(100);
        timer.start();
    }
    QVERIFY(timer.elapsed() < 1000);
}

void TestLiveVideo::explainsProblems()
{
    QVERIFY(LiveVideo::isAddress("rtsp://user:word@192.168.0.10:554/stream"));
    QVERIFY(LiveVideo::isAddress("udp://:5600"));
    for (const char *text : {"", "192.168.0.10", "rtsp://", "file:///C:/video.ts", "C:/video.ts"})
        QVERIFY(!LiveVideo::isAddress(QString::fromLatin1(text)));

    LiveVideo live;
    live.setProperty("address", "camera");
    live.start();
    QVERIFY(!live.isActive());
    QVERIFY(!live.errorText().isEmpty());

    live.setProperty("address", "tcp://127.0.0.1:1"); // nobody listens there
    live.setProperty("folder", recordings());
    live.start();
    QTRY_COMPARE_WITH_TIMEOUT(live.state(), LiveVideo::Waiting, 10'000);
    QVERIFY(!live.errorText().isEmpty());
    QVERIFY(!live.errorText().contains("127.0.0.1"));
    live.stop();
    QCOMPARE(live.errorText(), QString());
}

QTEST_GUILESS_MAIN(TestLiveVideo)
#include "tst_live_video.moc"
