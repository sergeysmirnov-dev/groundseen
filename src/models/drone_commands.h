// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mavlink/command_runner.h"
#include "models/live_link.h"

#include <QGeoCoordinate>
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

// Simple commands for a live drone. Off until the user has read the warning, and off again
// after every connection. Only copters with ArduPilot are supported.
class DroneCommands : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(LiveLink *link READ link WRITE setLink NOTIFY linkChanged REQUIRED)
    Q_PROPERTY(bool supported READ isSupported NOTIFY changed)
    Q_PROPERTY(bool enabled READ isEnabled NOTIFY changed)

    // What makes sense now, by the newest data and not by the time cursor.
    Q_PROPERTY(bool canTakeOff READ canTakeOff NOTIFY changed)
    Q_PROPERTY(bool canFly READ canFly NOTIFY changed)
    Q_PROPERTY(bool canStop READ canStop NOTIFY changed)
    // The drone follows its stored route.
    Q_PROPERTY(bool flyingRoute READ isFlyingRoute NOTIFY changed)
    Q_PROPERTY(int heightM READ heightM NOTIFY changed)
    // The drone reports the angles of a gimbal: from the horizon and from its nose.
    Q_PROPERTY(bool canAim READ canAim NOTIFY changed)
    Q_PROPERTY(int cameraPitchDeg READ cameraPitchDeg NOTIFY changed)
    Q_PROPERTY(int cameraYawDeg READ cameraYawDeg NOTIFY changed)

    // The last command and the answer of the autopilot.
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(bool failed READ hasFailed NOTIFY changed)

public:
    explicit DroneCommands(QObject *parent = nullptr);

    Q_INVOKABLE void enable();
    Q_INVOKABLE void takeOff(double heightM);
    Q_INVOKABLE void flyTo(const QGeoCoordinate &coordinate, double heightM);
    // The route has to be in the drone already. Takes off when the drone is on the ground.
    Q_INVOKABLE void startRoute();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void returnHome();
    Q_INVOKABLE void aimCamera(double pitchDeg, double yawDeg);
    // The place is taken at the height of the takeoff point.
    Q_INVOKABLE void watchPlace(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void clearStatus();

    LiveLink *link() const { return m_link; }
    void setLink(LiveLink *link);
    bool isSupported() const { return m_view.supported; }
    bool isEnabled() const { return m_enabled; }
    bool canTakeOff() const { return m_view.canTakeOff; }
    bool canFly() const { return m_view.canFly; }
    bool canStop() const { return m_view.canStop; }
    bool isFlyingRoute() const { return m_view.flyingRoute; }
    int heightM() const { return m_view.heightM; }
    bool canAim() const { return m_view.canAim; }
    int cameraPitchDeg() const { return m_view.cameraPitchDeg; }
    int cameraYawDeg() const { return m_view.cameraYawDeg; }
    QString statusText() const;
    bool hasFailed() const;

    // Follows after the fence has been stored in the drone.
    void setFenceActive(bool active);

signals:
    void linkChanged();
    void changed();

private:
    enum class Action { None, TakeOff, Fly, Stop, Return, StartRoute, AimCamera, Fence };

    // One command at a time. Flying, the camera and the fence are independent, so each has its own.
    struct Channel {
        Action action = Action::None;
        groundseen::CommandRunner runner;

        bool hasFailed() const;
        QString statusText() const;
    };

    struct View {
        bool supported = false;
        bool canTakeOff = false;
        bool canFly = false;
        bool canStop = false;
        bool flyingRoute = false;
        int heightM = 0;
        bool canAim = false;
        int cameraPitchDeg = 0;
        int cameraYawDeg = 0;

        bool operator==(const View &) const = default;
    };

    void reset();
    void receive(const std::vector<groundseen::ReceivedMessage> &messages, std::int64_t nowUs);
    void updateView(std::int64_t nowUs);
    void requestMissingData(std::int64_t nowUs);
    void run(Channel &channel, Action action, std::vector<groundseen::Command> steps);

    QPointer<LiveLink> m_link;
    bool m_enabled = false;
    View m_view;
    bool m_motorsRunning = false;
    Channel m_flying;
    Channel m_camera;
    Channel m_fence;
    std::int64_t m_nextRequestUs = 0;
    int m_requestCount = 0;
};
