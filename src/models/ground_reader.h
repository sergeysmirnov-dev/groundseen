// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"
#include "core/ground.h"

#include <QObject>
#include <QString>

#include <memory>
#include <optional>

struct GroundRequest {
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
};

// Reads the ground around the area too, so far as there are files. Slow, so call it from a
// worker thread.
[[nodiscard]] GroundResult readGround(const GroundRequest &request);

// Reads in a worker thread. A new request replaces the one that is still running.
class GroundReader : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    void request(const GroundRequest &request);
    void cancel() { ++m_lastRequest; }

signals:
    void finished(const GroundResult &result);

private:
    int m_lastRequest = 0;
};
