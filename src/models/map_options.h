// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/track_colors.h"

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// How the map looks: layers, track color, background and the server that sends it.
class MapOptions : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool trackVisible MEMBER m_trackVisible NOTIFY trackVisibleChanged)
    Q_PROPERTY(bool eventsVisible MEMBER m_eventsVisible NOTIFY eventsVisibleChanged)
    Q_PROPERTY(bool markersVisible MEMBER m_markersVisible NOTIFY markersVisibleChanged)
    Q_PROPERTY(bool coverageVisible MEMBER m_coverageVisible NOTIFY coverageVisibleChanged)
    Q_PROPERTY(bool cameraFrameVisible MEMBER m_cameraFrameVisible NOTIFY cameraFrameVisibleChanged)

    Q_PROPERTY(TrackColors::ColorBy trackColorBy MEMBER m_trackColorBy NOTIFY trackColorByChanged)

    // From -1 to 1, 0 changes nothing.
    Q_PROPERTY(double brightness MEMBER m_brightness NOTIFY brightnessChanged)
    Q_PROPERTY(double contrast MEMBER m_contrast NOTIFY contrastChanged)
    Q_PROPERTY(double saturation MEMBER m_saturation NOTIFY saturationChanged)

    // Empty for OpenStreetMap. The address may contain a personal key.
    Q_PROPERTY(QString tileUrl MEMBER m_tileUrl NOTIFY tileUrlChanged)
    Q_PROPERTY(QString attribution MEMBER m_attribution NOTIFY attributionChanged)

public:
    explicit MapOptions(QObject *parent = nullptr);

    // Text for the user, empty when the address can be used.
    Q_INVOKABLE static QString tileUrlProblem(const QString &tileUrl);

signals:
    void trackVisibleChanged();
    void eventsVisibleChanged();
    void markersVisibleChanged();
    void coverageVisibleChanged();
    void cameraFrameVisibleChanged();
    void trackColorByChanged();
    void brightnessChanged();
    void contrastChanged();
    void saturationChanged();
    void tileUrlChanged();
    void attributionChanged();

private:
    bool m_trackVisible = true;
    bool m_eventsVisible = true;
    bool m_markersVisible = true;
    bool m_coverageVisible = true;
    bool m_cameraFrameVisible = true;
    TrackColors::ColorBy m_trackColorBy = TrackColors::OneColor;
    double m_brightness = 0;
    double m_contrast = 0;
    double m_saturation = 0;
    QString m_tileUrl;
    QString m_attribution;
};
