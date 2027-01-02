// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/hint_search.h"
#include "models/hint_signs.h"

#include <QSignalSpy>
#include <QTest>

namespace {

const QGeoCoordinate kPlace(44.8, 20.4);

HintItem hintAt(double eastM, int percent = 50)
{
    HintItem hint;
    hint.coordinate = kPlace.atDistanceAndAzimuth(eastM, 90);
    hint.percent = percent;
    return hint;
}

} // namespace

class TestHintSigns : public QObject
{
    Q_OBJECT

private slots:
    void joinsWhatLiesOnEachOther();
    void comesApartAtTheSaidZoom();
    void onePlaceNeverComesApart();
    void leavesOutWhatHasNoSign();
    void staysWhileMoreIsFound();
    void changesInStepsOfTheZoom();
};

void TestHintSigns::joinsWhatLiesOnEachOther()
{
    // At this zoom a pixel is about 1.7 m.
    HintSigns signs;
    signs.setZoomLevel(16);
    signs.setHints({hintAt(0, 40), hintAt(20, 90), hintAt(200, 30)});
    QCOMPARE(signs.signs().size(), 2);
    QCOMPARE(signs.signs()[0].count, 2);
    QCOMPARE(signs.signs()[0].best, 1);
    QCOMPARE(signs.signs()[0].percent, 90);
    QCOMPARE(signs.signs()[1].count, 1);
    QCOMPARE(signs.signs()[1].best, 2);
}

void TestHintSigns::comesApartAtTheSaidZoom()
{
    HintSigns signs;
    signs.setZoomLevel(12);
    signs.setHints({hintAt(0), hintAt(20), hintAt(35)});
    QCOMPARE(signs.signs().size(), 1);
    const double zoom = signs.signs().first().splitZoom;
    QVERIFY(zoom > 12 && zoom < 19);
    signs.setZoomLevel(zoom - 0.5);
    QCOMPARE(signs.signs().size(), 1);
    signs.setZoomLevel(zoom);
    QVERIFY(signs.signs().size() > 1);
}

void TestHintSigns::onePlaceNeverComesApart()
{
    HintSigns signs;
    signs.setZoomLevel(19);
    signs.setHints({hintAt(0), hintAt(0)});
    QCOMPARE(signs.signs().size(), 1);
    QVERIFY(signs.signs().first().splitZoom > 30);
}

void TestHintSigns::leavesOutWhatHasNoSign()
{
    HintItem checked = hintAt(0);
    checked.verdict = HintSearch::Mistake;
    HintSigns signs;
    signs.setZoomLevel(16);
    signs.setHints({checked, HintItem(), hintAt(5)});
    QCOMPARE(signs.signs().size(), 1);
    QCOMPARE(signs.signs().first().count, 1);
    QCOMPARE(signs.signs().first().best, 2);
}

void TestHintSigns::staysWhileMoreIsFound()
{
    HintSigns signs;
    signs.setZoomLevel(16);
    signs.setHints({hintAt(0)});
    signs.setHints({hintAt(0), hintAt(10, 95), hintAt(15)});
    QCOMPARE(signs.signs().size(), 1);
    QCOMPARE(signs.signs().first().count, 3);
    QCOMPARE(signs.signs().first().coordinate, hintAt(0).coordinate);
}

void TestHintSigns::changesInStepsOfTheZoom()
{
    HintSigns signs;
    signs.setZoomLevel(16);
    signs.setHints({hintAt(0), hintAt(60), hintAt(120)});
    const auto before = signs.signs();
    QSignalSpy changes(&signs, &HintSigns::signsChanged);
    signs.setZoomLevel(16.4);
    QCOMPARE(changes.count(), 0);
    QCOMPARE(signs.signs(), before);
}

QTEST_APPLESS_MAIN(TestHintSigns)
#include "tst_hint_signs.moc"
