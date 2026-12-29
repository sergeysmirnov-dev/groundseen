// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/flight_replay.h"
#include "sources/udp_link.h"

#include <QObject>
#include <QPointer>
#include <QThread>
#include <QtQml/qqmlregistration.h>

// Connection to a drone in the air. Receives and records in a worker thread and passes
// the data to the flight on the screen.
class LiveLink : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FlightReplay *flight READ flight WRITE setFlight NOTIFY flightChanged REQUIRED)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    // Why the last start failed, empty when it did not.
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    // Listens to programs on this computer and not to the network.
    Q_PROPERTY(bool localOnly MEMBER m_localOnly NOTIFY localOnlyChanged)
    // Every flight is recorded there.
    Q_PROPERTY(QString logFolder MEMBER m_logFolder NOTIFY logFolderChanged)

public:
    explicit LiveLink(QObject *parent = nullptr);
    ~LiveLink() override;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // Where a drone or a radio has to send its data. A computer may have several addresses.
    Q_INVOKABLE static QStringList addresses();

    FlightReplay *flight() const { return m_flight; }
    void setFlight(FlightReplay *flight);
    int port() const { return m_port; }
    void setPort(int port);
    bool isActive() const { return m_active; }
    QString problem() const { return m_problem; }

    // Nothing is sent to a drone before it has been chosen.
    void setTarget(std::uint8_t systemId);
    void send(const groundseen::Command &command, int attempt);
    void send(const groundseen::Speeds &speeds);
    void send(const groundseen::PlanMessage &message);

signals:
    // After the flight has taken the data.
    void received(const std::vector<groundseen::ReceivedMessage> &messages, qint64 nowUs);
    void flightChanged();
    void portChanged();
    void activeChanged();
    void problemChanged();
    void localOnlyChanged();
    void logFolderChanged();

private:
    void setActive(bool active);
    void setProblem(const QString &problem);

    QPointer<FlightReplay> m_flight;
    int m_port = 14'550; // usual for ground stations
    bool m_active = false;
    QString m_problem;
    bool m_localOnly = false;
    QString m_logFolder;
    QThread m_thread;
    groundseen::UdpLink *m_link = nullptr; // lives in the worker thread
};
