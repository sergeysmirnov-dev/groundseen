// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_replay.h"

#include <QColor>
#include <QGeoCoordinate>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

#include <span>

// A part of the track drawn with one color.
struct TrackPieceItem {
    Q_GADGET
    QML_VALUE_TYPE(trackPieceItem)
    Q_PROPERTY(QList<QGeoCoordinate> path MEMBER path)
    Q_PROPERTY(QColor color MEMBER color)

public:
    QList<QGeoCoordinate> path;
    QColor color;
};

struct LegendItem {
    Q_GADGET
    QML_VALUE_TYPE(legendItem)
    Q_PROPERTY(QString text MEMBER text)
    Q_PROPERTY(QColor color MEMBER color)

public:
    QString text;
    QColor color;
};

// The track for the map, colored by altitude, speed or GPS accuracy.
// It always comes in short pieces: Qt cuts a line at the edge of the map very slowly
// when the line has many thousands of points.
class TrackColors : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    Q_PROPERTY(ColorBy colorBy READ colorBy WRITE setColorBy NOTIFY colorByChanged)
    Q_PROPERTY(QList<TrackPieceItem> pieces READ pieces NOTIFY piecesChanged)
    // Empty when the track has one color.
    Q_PROPERTY(QList<LegendItem> legend READ legend NOTIFY piecesChanged)

public:
    enum ColorBy { OneColor, Altitude, Speed, GpsAccuracy };
    Q_ENUM(ColorBy)

    explicit TrackColors(QObject *parent = nullptr);

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);
    ColorBy colorBy() const { return m_colorBy; }
    void setColorBy(ColorBy colorBy);

    // Makes the texts again in the current language.
    Q_INVOKABLE void retranslate() { update(); }

    QList<TrackPieceItem> pieces() const { return m_pieces; }
    QList<LegendItem> legend() const { return m_legend; }

signals:
    void flightChanged();
    void colorByChanged();
    void piecesChanged();

private:
    void update();
    void addPiece(std::span<const groundseen::PositionSample> positions, const QColor &color);

    QPointer<FlightReplay> m_flight;
    ColorBy m_colorBy = OneColor;
    QList<TrackPieceItem> m_pieces;
    QList<LegendItem> m_legend;
};
