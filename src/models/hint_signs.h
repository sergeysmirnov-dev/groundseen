// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/hint_items.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

// The signs of the hints on the map. Signs that would lie on each other become one with a number, and
// closer to the ground they come apart. This depends only on the zoom, so moving the map changes nothing.
class HintSigns : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // In the order in which they were found, so that new ones do not move the signs. Those without a place
    // and those that somebody has checked get no sign.
    Q_PROPERTY(QList<HintItem> hints READ hints WRITE setHints NOTIFY hintsChanged)
    Q_PROPERTY(double zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY zoomLevelChanged)
    Q_PROPERTY(QList<HintSignItem> signs READ signs NOTIFY signsChanged)

public:
    using QObject::QObject;

    QList<HintItem> hints() const { return m_hints; }
    void setHints(const QList<HintItem> &hints);
    double zoomLevel() const { return m_zoomLevel; }
    void setZoomLevel(double zoomLevel);
    QList<HintSignItem> signs() const { return m_signs; }

signals:
    void hintsChanged();
    void zoomLevelChanged();
    void signsChanged();

private:
    void update();

    QList<HintItem> m_hints;
    double m_zoomLevel = 0;
    double m_usedZoom = 0;
    QList<HintSignItem> m_signs;
};
