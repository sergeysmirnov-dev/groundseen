// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QTranslator>
#include <QtQml/qqmlregistration.h>

// Language of the interface, "en" or "ru". Starts with the language of the system.
// Bindings with qsTr() follow a change by themselves. Texts made in C++ are made again
// by their owners after codeChanged.
class Language : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString code READ code WRITE setCode NOTIFY codeChanged)

public:
    explicit Language(QObject *parent = nullptr);

    QString code() const { return m_code; }
    // Ignores unknown languages: the value may come from a damaged settings file.
    void setCode(const QString &code);

signals:
    void codeChanged();

private:
    void load();

    QString m_code;
    QTranslator m_texts;
    QTranslator m_qtTexts; // standard buttons and dialogs
};
