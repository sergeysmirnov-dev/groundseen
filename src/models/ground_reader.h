// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "core/ground.h"
#include "models/height_pictures.h"

#include <QList>
#include <QObject>
#include <QPoint>
#include <QString>

#include <memory>
#include <optional>

struct GroundRequest {
    // Stands for the heights that the program gets by itself, see HeightPictures.
    static const QString fromInternet;

    QString folder; // with .hgt files
    groundseen::LocalFrame frame;
    // The corners of the area where the heights must be known.
    groundseen::GroundPoint southWest;
    groundseen::GroundPoint northEast;
    // Zero height: the ground at the takeoff point or, when it is unknown, a height above the sea.
    std::optional<groundseen::GeoPoint> takeoff;
    double homeAboveSeaM = 0;
};

struct GroundResult {
    std::shared_ptr<const groundseen::Ground> ground; // flat when a file is missing
    QString missingFile; // the first one
    QList<QPoint> missingPictures;
    bool loading = false; // the pictures are on their way, there will be another result
    bool notLoaded = false; // they did not come
};

// Reads the ground around the area too, so far as there are files. Slow, so call it from a
// worker thread.
[[nodiscard]] GroundResult readGround(const GroundRequest &request);

// Reads in a worker thread and gets what is missing from the internet, if the request says so. A new
// request replaces the one that is still running.
class GroundReader : public QObject
{
    Q_OBJECT

public:
    explicit GroundReader(QObject *parent = nullptr);

    void request(const GroundRequest &request);
    void cancel();

signals:
    void finished(const GroundResult &result);

private:
    void read(bool mayLoad);
    void take(GroundResult result, bool mayLoad);

    GroundRequest m_request;
    int m_lastRequest = 0;
    HeightDownload m_download;
};
