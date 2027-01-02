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

    // It is heard, but does not say where it is. Many drones wait until somebody asks.
    Q_PROPERTY(bool positionMissing READ isPositionMissing NOTIFY changed)

    // What makes sense now, by the newest data and not by the time cursor.
    Q_PROPERTY(bool canTakeOff READ canTakeOff NOTIFY changed)
    Q_PROPERTY(bool canFly READ canFly NOTIFY changed)
    Q_PROPERTY(bool canStop READ canStop NOTIFY changed)
    // The drone follows its stored route.
    Q_PROPERTY(bool flyingRoute READ isFlyingRoute NOTIFY changed)
    Q_PROPERTY(int heightM READ heightM NOTIFY changed)
    // The drone reports the angles of a gimbal: from the horizon and from its nose.
    Q_PROPERTY(bool canAim READ canAim NOTIFY changed)
    // Pitch from the horizon, yaw from the nose of the drone: what a command sets.
    Q_PROPERTY(int cameraPitchDeg READ cameraPitchDeg NOTIFY changed)
    Q_PROPERTY(int cameraYawDeg READ cameraYawDeg NOTIFY changed)
    // How wide the camera sees, 0 when it does not say.
    Q_PROPERTY(int viewAngleDeg READ viewAngleDeg NOTIFY changed)
    // From 0 to 100, -1 when it does not say.
    Q_PROPERTY(int zoomPercent READ zoomPercent NOTIFY changed)
    // It was zoomed and reports the same angle as before: the filmed area on the map is wrong.
    Q_PROPERTY(bool zoomNotReported READ isZoomNotReported NOTIFY changed)

    // The drone accepts speeds from the sticks on the screen.
    Q_PROPERTY(bool canSteer READ canSteer NOTIFY changed)
    // Somebody holds a stick now.
    Q_PROPERTY(bool steering READ isSteering NOTIFY steeringChanged)
    // With a stick pushed all the way.
    Q_PROPERTY(double steeringSpeedMps READ steeringSpeedMps WRITE setSteeringSpeedMps NOTIFY
                   steeringSpeedMpsChanged)

    // The last command and the answer of the autopilot.
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(bool failed READ hasFailed NOTIFY changed)
    // The status text speaks of a command that has no answer yet.
    Q_PROPERTY(bool waiting READ isWaiting NOTIFY changed)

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
    // 1 zooms in, -1 out, until 0 stops it.
    Q_INVOKABLE void zoomCamera(int direction);
    // Ends the route or the braking, then the drone hovers and waits for the sticks.
    Q_INVOKABLE void takeControl();
    // Positions of the sticks from -1 to 1. Repeated to the drone until it is released or gets
    // another command.
    Q_INVOKABLE void steer(double forward, double right, double up, double turn);
    Q_INVOKABLE void release();
    Q_INVOKABLE void clearStatus();

    LiveLink *link() const { return m_link; }
    void setLink(LiveLink *link);
    bool isSupported() const { return m_view.supported; }
    bool isEnabled() const { return m_enabled; }
    bool isPositionMissing() const { return m_view.positionMissing; }
    bool canTakeOff() const { return m_view.canTakeOff; }
    bool canFly() const { return m_view.canFly; }
    bool canStop() const { return m_view.canStop; }
    bool isFlyingRoute() const { return m_view.flyingRoute; }
    int heightM() const { return m_view.heightM; }
    bool canAim() const { return m_view.canAim; }
    int cameraPitchDeg() const { return m_view.cameraPitchDeg; }
    int cameraYawDeg() const { return m_view.cameraYawDeg; }
    int viewAngleDeg() const { return m_view.viewAngleDeg; }
    int zoomPercent() const { return m_view.zoomPercent; }
    bool isZoomNotReported() const { return m_view.zoomNotReported; }
    bool canSteer() const { return m_view.canSteer; }
    bool isSteering() const { return m_steering; }
    double steeringSpeedMps() const { return m_steeringSpeedMps; }
    void setSteeringSpeedMps(double speedMps);
    QString statusText() const;
    bool hasFailed() const;
    bool isWaiting() const;

    // Follows after the fence has been stored in the drone.
    void setFenceActive(bool active);

signals:
    void linkChanged();
    // The autopilot started again and has forgotten what it was asked for.
    void restarted();
    void changed();
    void steeringChanged();
    void steeringSpeedMpsChanged();

private:
    enum class Action { None, TakeOff, Fly, Stop, Return, TakeControl, StartRoute, AimCamera, Zoom, Fence };

    // One command at a time. These are independent, so each has its own.
    struct Channel {
        Action action = Action::None;
        groundseen::CommandRunner runner;

        bool hasFailed() const;
        QString name() const;
        QString statusText() const;
    };

    struct View {
        bool supported = false;
        bool positionMissing = false;
        bool canTakeOff = false;
        bool canFly = false;
        bool canStop = false;
        bool flyingRoute = false;
        int heightM = 0;
        bool canAim = false;
        int cameraPitchDeg = 0;
        int cameraYawDeg = 0;
        int viewAngleDeg = 0;
        int zoomPercent = -1;
        bool zoomNotReported = false;
        bool canSteer = false;

        bool operator==(const View &) const = default;
    };

    void reset();
    void receive(const std::vector<groundseen::ReceivedMessage> &messages, std::int64_t nowUs);
    void updateView(std::int64_t nowUs);
    void noticeRestart(const std::vector<groundseen::ReceivedMessage> &messages);
    void updateRefusal(std::int64_t nowUs);
    void requestMissingData(std::int64_t nowUs);
    void sendSteering();
    void endSteering(int stopMessages);
    void run(Channel &channel, Action action, std::vector<groundseen::Command> steps);

    QPointer<LiveLink> m_link;
    bool m_enabled = false;
    View m_view;
    bool m_motorsRunning = false;
    Channel m_flying;
    Channel m_camera;
    Channel m_zoom;
    Channel m_fence;
    // Why the last flying command was refused, in the words of the autopilot.
    QString m_refusal;
    std::int64_t m_lastReceivedUs = 0;
    std::int64_t m_flyingStartedUs = 0;
    std::int64_t m_refusedUs = 0;

    std::int64_t m_nextRequestUs = 0;
    int m_requestCount = 0;
    bool m_positionArrived = false;
    std::uint32_t m_uptimeMs = 0;

    int m_zoomDirection = 0;

    double m_steeringSpeedMps = 3;
    bool m_steering = false;
    groundseen::Speeds m_speeds;
    int m_stopMessagesLeft = 0;
};
