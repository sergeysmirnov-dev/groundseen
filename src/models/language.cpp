// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/language.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlEngine>

Language::Language(QObject *parent)
    : QObject(parent)
    , m_code(QLocale::system().language() == QLocale::Russian ? QStringLiteral("ru") : QStringLiteral("en"))
{
    load();
}

void Language::setCode(const QString &code)
{
    if (code == m_code || (code != QLatin1String("en") && code != QLatin1String("ru")))
        return;
    m_code = code;
    load();
    if (QQmlEngine *engine = qmlEngine(this))
        engine->retranslate();
    emit codeChanged();
}

void Language::load()
{
    QCoreApplication::removeTranslator(&m_texts);
    QCoreApplication::removeTranslator(&m_qtTexts);
    // The English file only holds the plural forms.
    if (m_texts.load(QStringLiteral(":/i18n/groundseen_") + m_code))
        QCoreApplication::installTranslator(&m_texts);
    if (m_qtTexts.load(QStringLiteral("qt_") + m_code, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QCoreApplication::installTranslator(&m_qtTexts);
    QLocale::setDefault(QLocale(m_code));
}
