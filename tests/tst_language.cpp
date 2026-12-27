// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/event_text.h"
#include "models/language.h"
#include "models/number_text.h"

#include <QSignalSpy>
#include <QTest>

using namespace groundseen;

class TestLanguage : public QObject
{
    Q_OBJECT

private slots:
    void textsAndNumbersFollowTheLanguage();
    void unknownLanguageIsIgnored();
    void countsHaveTheRightForm_data();
    void countsHaveTheRightForm();
};

void TestLanguage::textsAndNumbersFollowTheLanguage()
{
    FlightEvent event;
    event.type = EventType::GpsLost;
    event.lastsToEnd = true;

    Language language;
    language.setCode(QStringLiteral("ru"));
    QCOMPARE(eventTitle(event), QStringLiteral("GPS пропал до конца записи"));
    QCOMPARE(numberText(12345.5, 1), QStringLiteral("12345,5"));
    language.setCode(QStringLiteral("en"));
    QCOMPARE(eventTitle(event), QStringLiteral("GPS lost until the end of the log"));
    QCOMPARE(numberText(12345.5, 1), QStringLiteral("12345.5"));
}

void TestLanguage::unknownLanguageIsIgnored()
{
    Language language;
    language.setCode(QStringLiteral("ru"));
    QSignalSpy changed(&language, &Language::codeChanged);
    language.setCode(QStringLiteral("xx"));
    language.setCode(QString());
    QCOMPARE(language.code(), QStringLiteral("ru"));
    QCOMPARE(changed.count(), 0);
}

void TestLanguage::countsHaveTheRightForm_data()
{
    QTest::addColumn<QString>("code");
    QTest::addColumn<int>("count");
    QTest::addColumn<QString>("text");
    QTest::newRow("en 2") << "en" << 2 << "Repeated 2 times";
    QTest::newRow("en 21") << "en" << 21 << "Repeated 21 times";
    QTest::newRow("ru 2") << "ru" << 2 << QStringLiteral("Повторилось 2 раза");
    QTest::newRow("ru 5") << "ru" << 5 << QStringLiteral("Повторилось 5 раз");
    QTest::newRow("ru 22") << "ru" << 22 << QStringLiteral("Повторилось 22 раза");
}

void TestLanguage::countsHaveTheRightForm()
{
    QFETCH(QString, code);
    QFETCH(int, count);
    Language language;
    language.setCode(code);
    FlightEvent event;
    event.type = EventType::AutopilotError;
    event.value = count;
    QTEST(eventDetail(event, {}), "text");
}

QTEST_GUILESS_MAIN(TestLanguage)
#include "tst_language.moc"
