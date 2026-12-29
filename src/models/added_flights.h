// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_loader.h"
#include "models/flight_notes.h"

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <vector>

// The logs that are counted together with the open flight. Reads them in worker threads.
class AddedFlights : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to the coverage check")

public:
    enum State {
        Reading,
        Counted,
        Unreadable,
        SameFlight, // is open or already in the list
        NoCoordinates,
        NoCameraAngles, // and the user has not said where the camera looked
        TooFar,
    };
    Q_ENUM(State)

    struct Flight {
        QString path;
        State state = Reading;
        std::shared_ptr<const LoadedFlight> log; // null until it is read
        FlightNotes::Camera camera; // what the user said about it when it was open

        const groundseen::VehicleData *vehicle() const { return log ? log->store.mainVehicle() : nullptr; }
        QString name() const;
        QString startText() const; // date and time, empty until it is known
    };

    using QObject::QObject;

    // Logs that are already in the list are not read again.
    void setPaths(const QStringList &paths);
    std::vector<Flight> &flights() { return m_flights; }
    const std::vector<Flight> &flights() const { return m_flights; }
    bool isReading() const;

signals:
    void changed(); // the list, or a log has been read

private:
    void read(const QString &path);

    std::vector<Flight> m_flights;
};

// A log in the list.
struct AddedFlightItem {
    Q_GADGET
    QML_VALUE_TYPE(addedFlightItem)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString startText MEMBER startText)
    Q_PROPERTY(int state MEMBER state)

public:
    QString name;
    QString startText; // empty until it is known
    int state = AddedFlights::Reading;

    bool operator==(const AddedFlightItem &) const = default; // needed for a list property
};
