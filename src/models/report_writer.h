// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/coverage_check.h"
#include "models/flight_notes.h"
#include "models/flight_replay.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// Collects what the screen knows about the flight and writes it as a PDF.
class ReportWriter : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(CoverageCheck *coverage MEMBER m_coverage NOTIFY coverageChanged REQUIRED)

public:
    explicit ReportWriter(QObject *parent = nullptr);

    // Returns an empty string or the reason of a failure.
    Q_INVOKABLE QString save(const QUrl &file) const;
    // File name to suggest.
    Q_INVOKABLE QString suggestedName() const;

signals:
    void coverageChanged();

private:
    const FlightReplay *flight() const;

    QPointer<CoverageCheck> m_coverage;
};
