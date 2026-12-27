// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_replay.h"

#include <QGeoCoordinate>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>

// What the user added to a flight. It is saved after every change in the data folder of the
// program and comes back when the same recording is opened again, even under another name.
class FlightNotes : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    // Corners of the area to check, empty when there is none.
    Q_PROPERTY(QList<QGeoCoordinate> site READ site WRITE setSite NOTIFY siteChanged)
    Q_PROPERTY(CameraDirection cameraDirection READ cameraDirection WRITE setCameraDirection NOTIFY
                   cameraDirectionChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

public:
    // Where the camera looked, according to the user.
    enum CameraDirection {
        NotConfirmed,
        FromLog,
        StraightDown, // a gimbal kept the camera vertical
        FixedDown,    // the camera tilted together with the drone
    };
    Q_ENUM(CameraDirection)

    explicit FlightNotes(QObject *parent = nullptr);

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);

    QList<QGeoCoordinate> site() const { return m_site; }
    void setSite(const QList<QGeoCoordinate> &corners);
    CameraDirection cameraDirection() const { return m_cameraDirection; }
    void setCameraDirection(CameraDirection direction);

    QString errorText() const { return m_errorText; }

signals:
    void flightChanged();
    // Another recording was opened and its notes were read.
    void reloaded();
    void siteChanged();
    void cameraDirectionChanged();
    void errorTextChanged();

private:
    QString filePath() const;
    void load();
    void save();
    void setErrorText(const QString &text);

    QPointer<FlightReplay> m_flight;
    QList<QGeoCoordinate> m_site;
    CameraDirection m_cameraDirection = NotConfirmed;
    QString m_errorText;
};
