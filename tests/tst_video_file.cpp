// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video/video_file.h"
#include "video_fixture.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace video;

namespace {

constexpr int kPictureCount = 200;
constexpr std::int64_t kPictureUs = 40'000;

int numberAt(VideoFile &file, std::int64_t timeUs)
{
    const auto picture = file.pictureAt(timeUs);
    return picture ? numberOf(picture->frame.toImage()) : -1;
}

} // namespace

class TestVideoFile : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void everyJumpIsExact_data();
    void everyJumpIsExact();
    void playsForwardAndBackward();
    void klvKeepsItsTime();
    void klvWithoutTimeStaysNextToItsPicture();
    void readingCanBeStopped();
    void damagedFileDoesNotStopIt();
    void cutFileDoesNotStopIt();
    void otherFilesAreRefused();

private:
    QString path(const QString &name) const { return m_folder.filePath(name); }

    QTemporaryDir m_folder;
};

void TestVideoFile::initTestCase()
{
    const VideoWriter::Settings plain{.withKlv = true};
    const VideoWriter::Settings reordered{.keyFrameEvery = 60, .bFrames = 2};
    QVERIFY(writeNumberedVideo(path("plain.ts"), plain, kPictureCount));
    for (const QString name : {"reordered.ts", "reordered.mkv"})
        QVERIFY(writeNumberedVideo(path(name), reordered, kPictureCount));
    VideoWriter::Settings mpeg4 = reordered;
    mpeg4.encoder = QStringLiteral("mpeg4");
    QVERIFY(writeNumberedVideo(path("reordered.mp4"), mpeg4, kPictureCount));
}

void TestVideoFile::everyJumpIsExact_data()
{
    QTest::addColumn<QString>("name");
    for (const char *name : {"plain.ts", "reordered.ts", "reordered.mkv", "reordered.mp4"})
        QTest::newRow(name) << path(QString::fromLatin1(name));
}

void TestVideoFile::everyJumpIsExact()
{
    QFETCH(QString, name);
    VideoFile file(name, readVideoIndex(name));
    QCOMPARE(file.errorText(), QString());
    QVERIFY(std::abs(file.index().durationUs - kPictureCount * kPictureUs) <= kPictureUs);

    // 77 and 200 have no common divisor: all pictures, in a wild order.
    for (int i = 0; i < kPictureCount; ++i) {
        const int number = i * 77 % kPictureCount;
        const auto picture = file.pictureAt(number * kPictureUs + kPictureUs / 2);
        QVERIFY(picture);
        QCOMPARE(numberOf(picture->frame.toImage()), number);
        QVERIFY(std::abs(picture->timeUs - number * kPictureUs) < 1000);
    }
    QCOMPARE(numberAt(file, -5'000'000), 0);
    QCOMPARE(numberAt(file, 3'600'000'000), kPictureCount - 1);
    QCOMPARE(numberAt(file, 0), 0);
}

void TestVideoFile::playsForwardAndBackward()
{
    VideoFile file(path("reordered.ts"), readVideoIndex(path("reordered.ts")));
    for (int number = 0; number < kPictureCount; ++number)
        QCOMPARE(numberAt(file, number * kPictureUs), number);
    for (int number = kPictureCount - 1; number > 150; --number)
        QCOMPARE(numberAt(file, number * kPictureUs), number);
}

void TestVideoFile::klvKeepsItsTime()
{
    const auto index = readVideoIndex(path("plain.ts"));
    QCOMPARE(index->klvPackets.size(), std::size_t(kPictureCount / 5));
    for (std::size_t i = 0; i < index->klvPackets.size(); ++i) {
        const DataPacket &data = index->klvPackets[i];
        const int number = int(i) * 5;
        QCOMPARE(data.bytes, "klv " + QByteArray::number(number));
        QVERIFY(std::abs(data.timeUs - number * kPictureUs) < 1000);
    }
}

void TestVideoFile::klvWithoutTimeStaysNextToItsPicture()
{
    QFile source(path("plain.ts"));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QByteArray content = source.readAll();
    // The time in the header of each data packet is replaced by filler bytes.
    int count = 0;
    for (qsizetype i = 0; (i = content.indexOf(QByteArray("\0\0\1\xFC", 4), i)) >= 0; i += 14, ++count) {
        content[i + 7] = 0;
        content.replace(i + 9, 5, QByteArray(5, '\xFF'));
    }
    QCOMPARE(count, kPictureCount / 5);
    QFile changed(path("no_time.ts"));
    QVERIFY(changed.open(QIODevice::WriteOnly) && changed.write(content) == content.size());
    changed.close();

    const auto index = readVideoIndex(changed.fileName());
    QCOMPARE(index->klvPackets.size(), std::size_t(count));
    for (const DataPacket &data : index->klvPackets)
        QVERIFY(std::abs(data.timeUs - data.bytes.sliced(4).toInt() * kPictureUs) <= 3 * kPictureUs);
}

void TestVideoFile::readingCanBeStopped()
{
    int calls = 0;
    const auto index = readVideoIndex(path("plain.ts"), [&calls](double) { return ++calls > 1; });
    QCOMPARE(calls, 1);
    QVERIFY(!index->errorText.isEmpty());
}

void TestVideoFile::damagedFileDoesNotStopIt()
{
    QFile source(path("plain.ts"));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QByteArray content = source.readAll();
    // Every tenth of a second or so something is wrong.
    for (qsizetype i = 5000; i + 40 < content.size(); i += 9973)
        content.replace(i, 40, QByteArray(40, 'x'));
    QFile damaged(path("damaged.ts"));
    QVERIFY(damaged.open(QIODevice::WriteOnly) && damaged.write(content) == content.size());
    damaged.close();

    VideoFile file(damaged.fileName(), readVideoIndex(damaged.fileName()));
    QCOMPARE(file.errorText(), QString());
    int shown = 0;
    for (int number = 0; number < kPictureCount; number += 7)
        shown += numberAt(file, number * kPictureUs) >= 0;
    QVERIFY(shown > 20);
}

void TestVideoFile::cutFileDoesNotStopIt()
{
    for (const QString name : {"plain.ts", "reordered.mkv"}) {
        const QString cutName = path("cut_" + name);
        QVERIFY(QFile::copy(path(name), cutName));
        QFile cut(cutName);
        QVERIFY(cut.resize(cut.size() / 2));
        VideoFile file(cutName, readVideoIndex(cutName));
        QCOMPARE(file.errorText(), QString());
        QCOMPARE(numberAt(file, 50 * kPictureUs), 50);
        QVERIFY(numberAt(file, 180 * kPictureUs) < 180);
    }
}

void TestVideoFile::otherFilesAreRefused()
{
    QFile text(path("text.ts"));
    QVERIFY(text.open(QIODevice::WriteOnly) && text.write("not a video") > 0);
    text.close();
    for (const QString &name : {text.fileName(), path("missing.ts"), QStringLiteral(GROUNDSEEN_TEST_DATA_DIR "/survey_flight.tlog")}) {
        const auto index = readVideoIndex(name);
        QVERIFY(!index->errorText.isEmpty());
        VideoFile file(name, index);
        QCOMPARE(file.errorText(), index->errorText);
        QVERIFY(!file.pictureAt(0));
    }
}

QTEST_GUILESS_MAIN(TestVideoFile)
#include "tst_video_file.moc"
