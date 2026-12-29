// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/photo_tags.h"
#include "models/picture_export.h"
#include "video_fixture.h"

#include <QBuffer>
#include <QDir>
#include <QMap>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

namespace {

constexpr std::int64_t kStartUs = 1'778'581'800'000'000; // 12 May 2026, 10:30 UTC
constexpr int kVideoS = 8;

bool isNear(double value, double expected, double tolerance)
{
    return std::abs(value - expected) <= tolerance;
}

// Tag and its value as it is in the file.
using Tags = QMap<int, QByteArray>;

quint32 number32(const QByteArray &bytes, qsizetype at = 0)
{
    return qFromBigEndian<quint32>(bytes.constData() + at);
}

double rational(const QByteArray &bytes, int index = 0)
{
    return double(number32(bytes, index * 8)) / number32(bytes, index * 8 + 4);
}

double degrees(const QByteArray &bytes)
{
    return rational(bytes, 0) + rational(bytes, 1) / 60 + rational(bytes, 2) / 3600;
}

Tags readDirectory(const QByteArray &tables, quint32 offset)
{
    const QMap<int, int> sizes{{1, 1}, {2, 1}, {3, 2}, {4, 4}, {5, 8}, {7, 1}};
    Tags tags;
    const int count = qFromBigEndian<quint16>(tables.constData() + offset);
    for (int i = 0; i < count; ++i) {
        const char *entry = tables.constData() + offset + 2 + 12 * i;
        const auto size = qsizetype(qFromBigEndian<quint32>(entry + 4)) * sizes.value(qFromBigEndian<quint16>(entry + 2));
        const char *value = size > 4 ? tables.constData() + qFromBigEndian<quint32>(entry + 8) : entry + 8;
        tags.insert(qFromBigEndian<quint16>(entry), QByteArray(value, size));
    }
    return tags;
}

struct Exif {
    Tags main;
    Tags photo;
    Tags place;
};

Exif readExif(const QByteArray &jpeg)
{
    if (!jpeg.startsWith("\xFF\xD8\xFF\xE1") || jpeg.mid(6, 6) != QByteArray("Exif\0\0", 6))
        return {};
    const QByteArray tables = jpeg.mid(12, qFromBigEndian<quint16>(jpeg.constData() + 4) - 8);
    Exif exif{.main = readDirectory(tables, number32(tables, 4))};
    exif.photo = readDirectory(tables, number32(exif.main.value(0x8769)));
    exif.place = readDirectory(tables, number32(exif.main.value(0x8825)));
    return exif;
}

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A flight that was read from its video, with everything the export needs.
struct Screen {
    FlightReplay flight;
    FlightNotes notes;
    CoverageCheck coverage;
    VideoPlayer player;
    FlightVideo video;
    PictureExport pictures;

    Screen()
    {
        notes.setFlight(&flight);
        coverage.setNotes(&notes);
        video.setPlayer(&player);
        video.setNotes(&notes);
        pictures.setVideo(&video);
        pictures.setCoverage(&coverage);
    }

    bool open(const QString &path)
    {
        flight.open(QUrl::fromLocalFile(path));
        const bool ready = QTest::qWaitFor([this] { return !flight.isLoading() && player.isLoaded(); });
        coverage.setVideoSize(video.pictureSize());
        return ready && QTest::qWaitFor([this] { return !coverage.isBusy(); });
    }
    bool save(const QString &folder)
    {
        pictures.start(QUrl::fromLocalFile(folder));
        return QTest::qWaitFor([this] { return !pictures.isRunning(); });
    }
};

} // namespace

class TestPictureExport : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void tagsCanBeReadBack();
    void southWestAndBelowTheSea();
    void unknownValuesAreLeftOut();
    void onlyJpegGetsTags();
    void pictureOnTheScreenKnowsItsPlace();
    void seriesKeepsItsStep();
    void onlyPicturesOfTheSite();
    void stepComesFromTheHeight();
    void nothingIsOverwritten();
    void nothingWithoutAVideo();

private:
    QTemporaryDir m_folder;
    QString m_video;
};

void TestPictureExport::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName(QStringLiteral("tst_picture_export"));
    QLocale::setDefault(QLocale::c());
    m_video = m_folder.filePath("flight.ts");
    QVERIFY(writeFlightVideo(m_video, kStartUs, kVideoS));
}

void TestPictureExport::init()
{
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
}

static QByteArray smallJpeg()
{
    QImage picture(16, 8, QImage::Format_RGB32);
    picture.fill(Qt::green);
    QBuffer buffer;
    picture.save(&buffer, "jpg");
    return buffer.data();
}

void TestPictureExport::tagsCanBeReadBack()
{
    const QByteArray jpeg = smallJpeg();
    const QByteArray tagged = withTags(jpeg, {.takenUs = kStartUs + 61'234'000,
                                              .size = {16, 8},
                                              .horizontalFovDeg = 60,
                                              .latitudeDeg = 44.8125,
                                              .longitudeDeg = 20.46123456,
                                              .heightAboveSeaM = 117.25,
                                              .directionDeg = 271.5});
    // The picture itself stays the same.
    QVERIFY(tagged.endsWith(jpeg.sliced(2)));
    QCOMPARE(QImage::fromData(tagged), QImage::fromData(jpeg));

    const Exif exif = readExif(tagged);
    QCOMPARE(exif.main.value(0x0132), QByteArray("2026:05:12 10:31:01\0", 20));
    QCOMPARE(exif.photo.value(0x9003), QByteArray("2026:05:12 10:31:01\0", 20));
    QCOMPARE(exif.photo.value(0x9291), QByteArray("234\0", 4));
    QCOMPARE(number32(exif.photo.value(0xA002)), 16U);
    QCOMPARE(number32(exif.photo.value(0xA003)), 8U);
    // 36 mm wide, so 18 / tan(30°) = 31.2.
    QCOMPARE(qFromBigEndian<quint16>(exif.photo.value(0xA405).constData()), 31);

    QCOMPARE(exif.place.value(0x01), QByteArray("N\0", 2));
    QCOMPARE(exif.place.value(0x03), QByteArray("E\0", 2));
    QVERIFY(isNear(degrees(exif.place.value(0x02)), 44.8125, 1e-8));
    QVERIFY(isNear(degrees(exif.place.value(0x04)), 20.46123456, 1e-8));
    QCOMPARE(exif.place.value(0x05), QByteArray(1, '\0'));
    QCOMPARE(rational(exif.place.value(0x06)), 117.25);
    QCOMPARE(rational(exif.place.value(0x07), 2), 1.234);
    QCOMPARE(rational(exif.place.value(0x11)), 271.5);
    QCOMPARE(exif.place.value(0x1D), QByteArray("2026:05:12\0", 11));
}

void TestPictureExport::southWestAndBelowTheSea()
{
    // This longitude is one step below 71 degrees and must not become 70° 60'.
    const Exif exif = readExif(withTags(
        smallJpeg(), {.takenUs = kStartUs, .latitudeDeg = -33.5, .longitudeDeg = -70.9999999999, .heightAboveSeaM = -12}));
    QCOMPARE(exif.place.value(0x01), QByteArray("S\0", 2));
    QCOMPARE(exif.place.value(0x03), QByteArray("W\0", 2));
    QCOMPARE(rational(exif.place.value(0x02), 0), 33);
    QCOMPARE(rational(exif.place.value(0x02), 1), 30);
    QCOMPARE(rational(exif.place.value(0x04), 0), 71);
    QCOMPARE(rational(exif.place.value(0x04), 1), 0);
    QCOMPARE(exif.place.value(0x05), QByteArray(1, '\1'));
    QCOMPARE(rational(exif.place.value(0x06)), 12);
}

void TestPictureExport::unknownValuesAreLeftOut()
{
    const Exif exif = readExif(withTags(smallJpeg(), {.takenUs = kStartUs, .latitudeDeg = 1, .longitudeDeg = 2}));
    QVERIFY(exif.place.contains(0x02));
    QVERIFY(!exif.place.contains(0x06));
    QVERIFY(!exif.place.contains(0x11));
    QVERIFY(!exif.photo.contains(0xA405));
}

void TestPictureExport::onlyJpegGetsTags()
{
    QVERIFY(withTags("\x89PNG", {}).isEmpty());
    QVERIFY(withTags({}, {}).isEmpty());
}

void TestPictureExport::pictureOnTheScreenKnowsItsPlace()
{
    Screen screen;
    QVERIFY(screen.open(m_video));
    screen.flight.seek(3);
    QTRY_COMPARE(numberOf(screen.player.picture().toImage()), 75);
    QCOMPARE(screen.pictures.suggestedName(), "flight_00-00-03-000.jpg");

    const QString path = m_folder.filePath("shown.jpg");
    QCOMPARE(screen.pictures.saveShown(QUrl::fromLocalFile(path)), QString());
    const QByteArray file = contentOf(path);
    QCOMPARE(numberOf(QImage::fromData(file)), 75);
    const Exif exif = readExif(file);
    const groundseen::KlvTelemetry expected = telemetryAt(kStartUs, 3);
    QVERIFY(isNear(degrees(exif.place.value(0x02)), -*expected.latitudeDeg, 2e-6));
    QVERIFY(isNear(degrees(exif.place.value(0x04)), *expected.longitudeDeg, 2e-6));
    QVERIFY(isNear(rational(exif.place.value(0x06)), 634, 0.5));
    QVERIFY(isNear(rational(exif.place.value(0x11)), 0, 0.1));

    QVERIFY(!screen.pictures.saveShown(QUrl::fromLocalFile(m_folder.filePath("no/such/folder.jpg"))).isEmpty());
}

void TestPictureExport::seriesKeepsItsStep()
{
    Screen screen;
    QVERIFY(screen.open(m_video));
    screen.pictures.prepare();
    // At 10 m/s one picture every two seconds.
    screen.pictures.setStepM(19.5);
    QCOMPARE(screen.pictures.count(), 4);

    QTemporaryDir folder;
    QVERIFY(screen.save(folder.path()));
    QCOMPARE(screen.pictures.resultText(), "Pictures saved: 4.");
    const QDir saved(screen.pictures.folder().toLocalFile());
    QCOMPARE(saved.dirName(), "flight_pictures");
    const QStringList names = saved.entryList(QDir::Files, QDir::Name);
    QCOMPARE(names.size(), 4);
    QCOMPARE(names.first(), "flight_00001.jpg");
    for (int i = 0; i < names.size(); ++i) {
        const QByteArray file = contentOf(saved.filePath(names[i]));
        QCOMPARE(numberOf(QImage::fromData(file)), i * 50);
        QVERIFY(isNear(degrees(readExif(file).place.value(0x02)), -*telemetryAt(kStartUs, i * 2).latitudeDeg, 2e-6));
    }
}

void TestPictureExport::onlyPicturesOfTheSite()
{
    Screen screen;
    QVERIFY(screen.open(m_video));
    // Five metres wide, below the drone in the fourth second. A picture shows 16 m to the north and south.
    const QGeoCoordinate middle(*telemetryAt(kStartUs, 4).latitudeDeg, *telemetryAt(kStartUs, 4).longitudeDeg);
    QList<QGeoCoordinate> site;
    for (const double azimuthDeg : {45.0, 135.0, 225.0, 315.0})
        site.append(middle.atDistanceAndAzimuth(3.5, azimuthDeg));
    screen.notes.setSite(site);
    screen.pictures.prepare();
    QVERIFY(screen.pictures.onlySite());
    screen.pictures.setStepM(1);
    const int siteCount = screen.pictures.count();
    QVERIFY(isNear(siteCount, 37, 3));
    screen.pictures.setOnlySite(false);
    QVERIFY(screen.pictures.count() > siteCount + 30);
}

void TestPictureExport::stepComesFromTheHeight()
{
    Screen screen;
    QVERIFY(screen.open(m_video));
    // From 50 m a picture is 32.5 m high, a fifth of it is 6.5 m.
    screen.pictures.prepare();
    QVERIFY(isNear(screen.pictures.stepM(), 6.5, 0.6));
    QVERIFY(!screen.pictures.onlySite());
}

void TestPictureExport::nothingIsOverwritten()
{
    Screen screen;
    QVERIFY(screen.open(m_video));
    screen.pictures.setStepM(50);
    QTemporaryDir folder;
    QVERIFY(screen.save(folder.path()));
    QVERIFY(screen.save(folder.path()));
    QCOMPARE(QDir(folder.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name),
             (QStringList{"flight_pictures", "flight_pictures (2)"}));

    QVERIFY(screen.save(folder.filePath("missing")));
    QVERIFY(screen.pictures.resultText().contains("Cannot create a folder"));
    QVERIFY(screen.pictures.folder().isEmpty());
}

void TestPictureExport::nothingWithoutAVideo()
{
    Screen screen;
    screen.pictures.prepare();
    QCOMPARE(screen.pictures.count(), 0);
    screen.pictures.start(QUrl::fromLocalFile(m_folder.path()));
    QVERIFY(!screen.pictures.isRunning());
    QVERIFY(!screen.pictures.saveShown(QUrl::fromLocalFile(m_folder.filePath("none.jpg"))).isEmpty());
}

QTEST_MAIN(TestPictureExport)
#include "tst_picture_export.moc"
