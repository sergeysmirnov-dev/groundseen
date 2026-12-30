// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/geo.h"

#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPoint>
#include <QString>

#include <map>
#include <optional>
#include <utility>
#include <vector>

// Heights of the ground from pictures that the program got from the internet: squares of a web map in
// which the color of a point is its height.
class HeightPictures
{
public:
    // Where they are kept, so that every square is loaded once.
    static QString folder();
    static QString fileOf(const QPoint &square);

    // Above the sea. Empty when a picture is missing.
    std::optional<double> heightM(const groundseen::GeoPoint &place);

    // Those that were asked for.
    QList<QPoint> missing() const;

private:
    std::optional<double> pointM(int column, int row);

    using Square = std::pair<int, int>; // column and row
    std::map<Square, std::vector<float>> m_pictures; // empty for a missing one
};

// Loads the missing ones.
class HeightDownload : public QObject
{
    Q_OBJECT

public:
    // With %1 for the zoom, %2 for the column and %3 for the row.
    static QString address;

    using QObject::QObject;

    void load(const QList<QPoint> &squares);
    void cancel();

signals:
    // Also when some of them could not be loaded.
    void finished();

private:
    QNetworkAccessManager m_network;
    int m_request = 0;
    int m_waitingCount = 0;
};
