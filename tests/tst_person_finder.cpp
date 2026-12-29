// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hints/person_finder.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

using namespace groundseen;

namespace {

// Finds red squares of 48 pixels, see tools/make_test_model.py.
const char kRedFinder[] = GROUNDSEEN_TEST_DATA_DIR "/red_finder.onnx";
constexpr int kSquarePx = 48;

QImage meadow(int widthPx, int heightPx)
{
    QImage picture(widthPx, heightPx, QImage::Format_RGB888);
    picture.fill(QColor(90, 120, 70));
    return picture;
}

void paintSquare(QImage &picture, int left, int top, const QColor &color = Qt::red)
{
    QPainter(&picture).fillRect(left, top, kSquarePx, kSquarePx, color);
}

std::vector<Finding> findIn(PersonFinder &finder, const QImage &picture)
{
    return finder.find({.rgb = picture.constBits(),
                        .widthPx = picture.width(),
                        .heightPx = picture.height(),
                        .bytesPerLine = picture.bytesPerLine()});
}

} // namespace

class TestPersonFinder : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void findsNothingInAMeadow();
    void findsWhereItIs();
    void reportsOneInTwoTilesOnce();
    void keepsTheFindingInsideThePicture();
    void findsTheSameInFullSize();
    void surestComesFirst();
    void explainsABadFile();
};

void TestPersonFinder::initTestCase()
{
    if (!PersonFinder::isAvailable())
        QSKIP("Built without ONNX Runtime.");
}

void TestPersonFinder::findsNothingInAMeadow()
{
    PersonFinder finder(kRedFinder, 1);
    QCOMPARE(finder.errorText(), std::string());
    QCOMPARE(findIn(finder, meadow(1000, 600)).size(), 0u);
    QCOMPARE(findIn(finder, QImage()).size(), 0u);
    QCOMPARE(finder.errorText(), std::string());
}

void TestPersonFinder::findsWhereItIs()
{
    PersonFinder finder(kRedFinder, 1);
    // An odd width, so that the lines of the picture have padding.
    QImage picture = meadow(701, 500);
    paintSquare(picture, 5 * kSquarePx, 3 * kSquarePx);
    const std::vector<Finding> findings = findIn(finder, picture);
    QCOMPARE(findings.size(), 1u);
    const PictureBox &box = findings.front().box;
    QCOMPARE(qRound(box.left), 5 * kSquarePx);
    QCOMPARE(qRound(box.top), 3 * kSquarePx);
    QCOMPARE(qRound(box.right), 6 * kSquarePx);
    QCOMPARE(qRound(box.bottom), 4 * kSquarePx);
    QVERIFY(findings.front().confidence > 0.9);
}

void TestPersonFinder::reportsOneInTwoTilesOnce()
{
    PersonFinder finder(kRedFinder, 1);
    // The second tile begins at 13 squares, so the common part has whole squares too.
    QImage picture = meadow(768 + 13 * kSquarePx, 400);
    paintSquare(picture, 14 * kSquarePx, kSquarePx);
    paintSquare(picture, 27 * kSquarePx, kSquarePx);
    const std::vector<Finding> findings = findIn(finder, picture);
    QCOMPARE(findings.size(), 2u);
}

void TestPersonFinder::keepsTheFindingInsideThePicture()
{
    PersonFinder finder(kRedFinder, 1);
    QImage picture = meadow(3 * kSquarePx, 2 * kSquarePx - 10);
    paintSquare(picture, 2 * kSquarePx, kSquarePx);
    const std::vector<Finding> findings = findIn(finder, picture);
    QCOMPARE(findings.size(), 1u);
    QCOMPARE(findings.front().box.bottom, double(picture.height()));
}

void TestPersonFinder::findsTheSameInFullSize()
{
    PersonFinder finder(kRedFinder, 1);
    QImage picture = meadow(700, 500);
    // The test model knows squares of 24 pixels of its input.
    QPainter(&picture).fillRect(5 * 24, 3 * 24, 24, 24, Qt::red);
    const PictureData data{.rgb = picture.constBits(), .widthPx = 700, .heightPx = 500, .bytesPerLine = picture.bytesPerLine()};
    const std::vector<Finding> findings = finder.find(data, PersonFinder::PictureSize::Full);
    QCOMPARE(findings.size(), 1u);
    QCOMPARE(qRound(findings.front().box.left), 5 * 24);
    QCOMPARE(qRound(findings.front().box.bottom), 4 * 24);
}

void TestPersonFinder::surestComesFirst()
{
    PersonFinder finder(kRedFinder, 1);
    QImage picture = meadow(700, 500);
    paintSquare(picture, 0, 0, QColor(150, 40, 40));
    paintSquare(picture, 4 * kSquarePx, 0);
    const std::vector<Finding> findings = findIn(finder, picture);
    QCOMPARE(findings.size(), 2u);
    QCOMPARE(qRound(findings[0].box.left), 4 * kSquarePx);
    QVERIFY(findings[0].confidence > findings[1].confidence);
}

void TestPersonFinder::explainsABadFile()
{
    const QTemporaryDir folder;
    PersonFinder missing((folder.path() + "/none.onnx").toStdString(), 1);
    QVERIFY(!missing.errorText().empty());
    QCOMPARE(findIn(missing, meadow(100, 100)).size(), 0u);

    const QString path = folder.filePath("damaged.onnx");
    QFile good(QString::fromUtf8(kRedFinder));
    QFile damaged(path);
    QVERIFY(good.open(QIODevice::ReadOnly) && damaged.open(QIODevice::WriteOnly));
    damaged.write(good.read(good.size() / 2));
    damaged.close();
    QVERIFY(!PersonFinder(path.toStdString(), 1).errorText().empty());
}

QTEST_APPLESS_MAIN(TestPersonFinder)
#include "tst_person_finder.moc"
