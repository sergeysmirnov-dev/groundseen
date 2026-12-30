// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/track_colors.h"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// How the map looks: layers, track color, background and the server that sends it.
class MapOptions : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool trackVisible MEMBER m_trackVisible NOTIFY trackVisibleChanged)
    Q_PROPERTY(bool eventsVisible MEMBER m_eventsVisible NOTIFY eventsVisibleChanged)
    Q_PROPERTY(bool markersVisible MEMBER m_markersVisible NOTIFY markersVisibleChanged)
    Q_PROPERTY(bool hintsVisible MEMBER m_hintsVisible NOTIFY hintsVisibleChanged)
    Q_PROPERTY(bool coverageVisible MEMBER m_coverageVisible NOTIFY coverageVisibleChanged)
    Q_PROPERTY(bool videoZoneVisible MEMBER m_videoZoneVisible NOTIFY videoZoneVisibleChanged)
    Q_PROPERTY(bool cameraFrameVisible MEMBER m_cameraFrameVisible NOTIFY cameraFrameVisibleChanged)
    Q_PROPERTY(bool planVisible MEMBER m_planVisible NOTIFY planVisibleChanged)

    Q_PROPERTY(TrackColors::ColorBy trackColorBy MEMBER m_trackColorBy NOTIFY trackColorByChanged)

    // From -1 to 1, 0 changes nothing.
    Q_PROPERTY(double brightness MEMBER m_brightness NOTIFY brightnessChanged)
    Q_PROPERTY(double contrast MEMBER m_contrast NOTIFY contrastChanged)
    Q_PROPERTY(double saturation MEMBER m_saturation NOTIFY saturationChanged)

    // Empty for OpenStreetMap. The address may contain a personal key or point to a folder.
    Q_PROPERTY(QString tileUrl MEMBER m_tileUrl NOTIFY tileUrlChanged)
    Q_PROPERTY(QString attribution MEMBER m_attribution NOTIFY attributionChanged)

    // Folder with .hgt files, the heights of the ground. Empty for flat ground.
    Q_PROPERTY(QString elevationFolder MEMBER m_elevationFolder NOTIFY elevationFolderChanged)
    // Without a folder the program may get the heights by itself.
    Q_PROPERTY(bool heightsFromInternet MEMBER m_heightsFromInternet NOTIFY elevationFolderChanged)
    // What to use now, for those who need the heights.
    Q_PROPERTY(QString elevationSource READ elevationSource NOTIFY elevationFolderChanged)

    // A folder often has fewer zoom levels than a server.
    Q_PROPERTY(int maximumZoom READ maximumZoom NOTIFY tileUrlChanged)

public:
    explicit MapOptions(QObject *parent = nullptr);

    // Text for the user, empty when the address can be used.
    Q_INVOKABLE static QString tileUrlProblem(const QString &tileUrl);
    // Address for a folder with tiles in zoom/x/y files, the usual order of map programs.
    // Empty when there are no such files.
    Q_INVOKABLE static QString tileUrlOfFolder(const QUrl &folder);

    // The path to keep in elevationFolder. Empty when the folder has no .hgt files.
    Q_INVOKABLE static QString elevationPathOf(const QUrl &folder);

    int maximumZoom() const;
    QString elevationSource() const;

signals:
    void trackVisibleChanged();
    void eventsVisibleChanged();
    void markersVisibleChanged();
    void hintsVisibleChanged();
    void coverageVisibleChanged();
    void videoZoneVisibleChanged();
    void cameraFrameVisibleChanged();
    void planVisibleChanged();
    void trackColorByChanged();
    void brightnessChanged();
    void contrastChanged();
    void saturationChanged();
    void tileUrlChanged();
    void attributionChanged();
    void elevationFolderChanged();

private:
    bool m_trackVisible = true;
    bool m_eventsVisible = true;
    bool m_markersVisible = true;
    bool m_hintsVisible = true;
    bool m_coverageVisible = true;
    bool m_videoZoneVisible = true;
    bool m_cameraFrameVisible = true;
    bool m_planVisible = true;
    TrackColors::ColorBy m_trackColorBy = TrackColors::OneColor;
    double m_brightness = 0;
    double m_contrast = 0;
    double m_saturation = 0;
    QString m_tileUrl;
    QString m_attribution;
    QString m_elevationFolder;
    bool m_heightsFromInternet = false;
};
