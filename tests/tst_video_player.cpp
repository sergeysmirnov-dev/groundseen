// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/video_player.h"
#include "video_fixture.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

constexpr int kPictureCount = 200;
constexpr double kPictureS = 0.04;

} // namespace

class TestVideoPlayer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void showsThePictureOfTheMoment();
    void onlyTheLastMomentMatters();
    void playsEveryPicture();
    void sinkMayComeLater();
    void anotherFileReplacesTheFirst();
    void indexIsNotReadTwice();
    void badFileIsReported();
    void canBeDeletedAtAnyTime();

private:
    QUrl file(const QString &name) const { return QUrl::fromLocalFile(m_folder.filePath(name)); }

    QTemporaryDir m_folder;
};

void TestVideoPlayer::initTestCase()
{
    QVERIFY(writeNumberedVideo(file("a.ts").toLocalFile(), {.withKlv = true}, kPictureCount));
    QVERIFY(writeNumberedVideo(file("b.ts").toLocalFile(), {.size = {640, 360}}, 50));
}

void TestVideoPlayer::showsThePictureOfTheMoment()
{
    VideoPlayer player;
    QVideoSink sink;
    player.setVideoSink(&sink);
    player.setTimeS(60 * kPictureS); // before the file is known
    player.setSource(file("a.ts"));
    QVERIFY(player.isLoading());
    QTRY_VERIFY(player.isLoaded());
    QVERIFY(!player.isLoading());
    QVERIFY(std::abs(player.durationS() - kPictureCount * kPictureS) < kPictureS);
    QCOMPARE(player.index()->klvPackets.size(), 40U);
    QTRY_COMPARE(player.pictureSize(), QSize(320, 180));
    QCOMPARE(numberOf(sink.videoFrame().toImage()), 60);
    QVERIFY(std::abs(player.pictureTimeS() - 60 * kPictureS) < 0.001);

    for (const int number : {150, 3, 199, 100}) {
        QSignalSpy changed(&player, &VideoPlayer::pictureChanged);
        player.setTimeS(number * kPictureS);
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(numberOf(sink.videoFrame().toImage()), number);
    }
    // The same picture is not shown again.
    QSignalSpy changed(&player, &VideoPlayer::pictureChanged);
    player.setTimeS(100.5 * kPictureS);
    QTest::qWait(100);
    QCOMPARE(changed.size(), 0);
}

void TestVideoPlayer::onlyTheLastMomentMatters()
{
    VideoPlayer player;
    player.setSource(file("a.ts"));
    QTRY_VERIFY(!player.pictureSize().isEmpty());
    QSignalSpy changed(&player, &VideoPlayer::pictureChanged);
    for (int number = 1; number < kPictureCount; ++number)
        player.setTimeS(number * kPictureS);
    QTRY_VERIFY(std::abs(player.pictureTimeS() - (kPictureCount - 1) * kPictureS) < 0.001);
    QVERIFY(changed.size() <= 2);
}

void TestVideoPlayer::playsEveryPicture()
{
    VideoPlayer player;
    player.setSource(file("a.ts"));
    QTRY_VERIFY(!player.pictureSize().isEmpty());
    for (int number = 1; number < 100; ++number) {
        player.setTimeS(number * kPictureS);
        QTRY_VERIFY(std::abs(player.pictureTimeS() - number * kPictureS) < 0.001);
        QCOMPARE(numberOf(player.picture().toImage()), number);
    }
}

void TestVideoPlayer::sinkMayComeLater()
{
    VideoPlayer player;
    player.setSource(file("a.ts"));
    QTRY_VERIFY(!player.pictureSize().isEmpty());
    QVideoSink sink;
    player.setVideoSink(&sink);
    QCOMPARE(numberOf(sink.videoFrame().toImage()), 0);
}

void TestVideoPlayer::anotherFileReplacesTheFirst()
{
    VideoPlayer player;
    QVideoSink sink;
    player.setVideoSink(&sink);
    player.setSource(file("a.ts"));
    player.setSource(file("b.ts")); // while the first one is being read
    QTRY_COMPARE(player.pictureSize(), QSize(640, 360));
    QVERIFY(std::abs(player.durationS() - 2) < kPictureS);

    player.setSource({});
    QVERIFY(!player.isLoaded());
    QVERIFY(!player.isLoading());
    QVERIFY(!sink.videoFrame().isValid());
    QTest::qWait(50);
    QVERIFY(!sink.videoFrame().isValid());
}

void TestVideoPlayer::indexIsNotReadTwice()
{
    const auto index = video::readVideoIndex(file("a.ts").toLocalFile());
    VideoPlayer player;
    player.open(file("a.ts"), index);
    QTRY_VERIFY(!player.pictureSize().isEmpty());
    QCOMPARE(player.index(), index);
}

void TestVideoPlayer::badFileIsReported()
{
    VideoPlayer player;
    player.setSource(file("missing.ts"));
    QTRY_VERIFY(!player.isLoading());
    QVERIFY(!player.isLoaded());
    QVERIFY(!player.errorText().isEmpty());
    // The next file starts without the old error.
    player.setSource(file("a.ts"));
    QVERIFY(player.errorText().isEmpty());
    QTRY_VERIFY(player.isLoaded());
}

void TestVideoPlayer::canBeDeletedAtAnyTime()
{
    for (int i = 0; i < 20; ++i) {
        VideoPlayer player;
        player.setSource(file("a.ts"));
        QTest::qWait(i * 3);
        player.setTimeS(i * 0.3);
    }
}

QTEST_GUILESS_MAIN(TestVideoPlayer)
#include "tst_video_player.moc"
