// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/drone_commands.h"

#include "core/camera_angles.h"
#include "core/link_quality.h"
#include "coverage/camera_track.h"
#include "mavlink/message_decoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

using namespace groundseen;

namespace {

constexpr double kFlyingHeightM = 1;
constexpr double kLowestSteeringM = 3;

// Several in a row, because one may be lost.
constexpr int kStopMessages = 5;

// A hand that only holds the stick must not move the drone.
double withoutDeadZone(double position)
{
    constexpr double deadZone = 0.08;
    if (!std::isfinite(position) || std::abs(position) <= deadZone)
        return 0;
    return std::copysign((std::min(std::abs(position), 1.0) - deadZone) / (1 - deadZone), position);
}

template <typename Sample>
bool arrivesNow(const TimeSeries<Sample> &series, std::int64_t nowUs)
{
    constexpr std::int64_t recentUs = 3'000'000;
    return !series.samples().empty() && nowUs - series.samples().back().timestampUs < recentUs;
}

bool isHeard(const VehicleData &vehicle, std::int64_t nowUs)
{
    return !vehicle.packets.samples().empty()
        && nowUs - vehicle.packets.samples().back().timestampUs <= kLinkTimeoutUs;
}

// What the operator can do about it, for the reasons that come up most often.
QString adviceFor(const QString &reasons)
{
    if (reasons.contains(QLatin1String("Position Estimate")) || reasons.contains(QLatin1String("waiting for home"))
        || reasons.contains(QLatin1String("inconsistent")))
        return DroneCommands::tr("The autopilot is still getting ready. Wait half a minute and try again.");
    if (reasons.contains(QLatin1String("Battery")) && reasons.contains(QLatin1String("failsafe")))
        return DroneCommands::tr("The battery is empty: change it and start the drone again.");
    return {};
}

} // namespace

DroneCommands::DroneCommands(QObject *parent) : QObject(parent) {}

void DroneCommands::setLink(LiveLink *link)
{
    if (m_link == link)
        return;
    if (m_link)
        m_link->disconnect(this);
    m_link = link;
    if (m_link) {
        connect(m_link, &LiveLink::activeChanged, this, &DroneCommands::reset);
        connect(m_link, &LiveLink::received, this, &DroneCommands::receive);
    }
    emit linkChanged();
    reset();
}

void DroneCommands::reset()
{
    endSteering(0);
    m_enabled = false;
    m_view = {};
    m_flying = {};
    m_camera = {};
    m_zoom = {};
    m_zoomDirection = 0;
    m_fence = {};
    m_refusal.clear();
    m_positionArrived = false;
    m_uptimeMs = 0;
    emit changed();
}

void DroneCommands::enable()
{
    if (m_enabled || !m_view.supported)
        return;
    m_enabled = true;
    m_nextRequestUs = 0;
    m_requestCount = 0;
    m_link->setTarget(m_link->flight()->liveSystemId());
    emit changed();
}

void DroneCommands::receive(const std::vector<ReceivedMessage> &messages, std::int64_t nowUs)
{
    m_lastReceivedUs = nowUs;
    noticeRestart(messages);
    const auto states = [this] {
        return std::array{m_flying.runner.state(), m_camera.runner.state(), m_zoom.runner.state(),
                          m_fence.runner.state()};
    };
    const auto before = states();
    const std::array channels{&m_flying, &m_camera, &m_zoom, &m_fence};
    if (m_enabled) {
        for (const ReceivedMessage &received : messages) {
            const mavlink_message_t &message = received.message;
            if (message.msgid != MAVLINK_MSG_ID_COMMAND_ACK || message.compid != MAV_COMP_ID_AUTOPILOT1
                || message.sysid != m_link->flight()->liveSystemId())
                continue;
            mavlink_command_ack_t answer;
            mavlink_msg_command_ack_decode(&message, &answer);
            for (Channel *channel : channels)
                channel->runner.onAnswer(answer, nowUs);
        }
        for (Channel *channel : channels) {
            if (const auto sending = channel->runner.takeDue(nowUs))
                m_link->send(sending->command, sending->attempt);
        }
        requestMissingData(nowUs);
    }
    if (states() != before)
        emit changed();
    updateRefusal(nowUs);
    updateView(nowUs);
    sendSteering();
}

void DroneCommands::noticeRestart(const std::vector<ReceivedMessage> &messages)
{
    constexpr std::uint32_t lateMs = 5'000; // packets may come in another order
    for (const ReceivedMessage &received : messages) {
        const std::optional<std::uint32_t> uptime = uptimeMs(received.message);
        if (!uptime || received.message.sysid != m_link->flight()->liveSystemId())
            continue;
        const bool isRestarted = *uptime + lateMs < m_uptimeMs;
        if (!isRestarted && *uptime < m_uptimeMs)
            continue;
        m_uptimeMs = *uptime;
        if (isRestarted) {
            clearStatus();
            emit restarted();
        }
    }
}

// The reason comes as a text, usually right after the answer.
void DroneCommands::updateRefusal(std::int64_t nowUs)
{
    constexpr std::int64_t patienceUs = 2'000'000;
    constexpr int maxReasons = 3;
    if (m_flying.runner.state() != CommandState::Rejected || !m_link->flight()->vehicle())
        return;
    if (m_refusedUs == 0)
        m_refusedUs = nowUs;
    if (nowUs - m_refusedUs > patienceUs)
        return;
    QStringList reasons;
    for (const MessageSample &message : m_link->flight()->vehicle()->messages.samples()) {
        if (message.timestampUs < m_flyingStartedUs || message.level == MessageLevel::Info)
            continue;
        QString reason = QString::fromStdString(message.text).simplified();
        for (const QLatin1String prefix : {QLatin1String("Arm: "), QLatin1String("PreArm: ")}) {
            if (reason.startsWith(prefix))
                reason.remove(0, prefix.size());
        }
        if (!reasons.contains(reason) && reasons.size() < maxReasons)
            reasons.append(reason);
    }
    const QString refusal = reasons.join(QLatin1Char('\n'));
    if (m_refusal == refusal)
        return;
    m_refusal = refusal;
    emit changed();
}

void DroneCommands::updateView(std::int64_t nowUs)
{
    View view;
    const VehicleData *vehicle = m_link->flight() ? m_link->flight()->vehicle() : nullptr;
    m_motorsRunning = false;
    if (vehicle && !vehicle->heartbeats.samples().empty() && !vehicle->packets.samples().empty()) {
        const bool heard = isHeard(*vehicle, nowUs);
        const auto &motion = vehicle->motion.samples();
        const double heightM = motion.empty() ? 0 : motion.back().altitudeAboveHomeM;
        m_motorsRunning = vehicle->heartbeats.samples().back().armed;
        view.supported = vehicle->kind == VehicleKind::ArduPilotCopter;
        // A position that came before may only be late.
        constexpr std::int64_t firstPatienceUs = 3'000'000;
        constexpr std::int64_t patienceUs = 10'000'000;
        view.positionMissing = heard
            && (motion.empty() ? nowUs - vehicle->packets.samples().front().timestampUs > firstPatienceUs
                               : nowUs - motion.back().timestampUs > patienceUs);
        if (m_enabled) {
            const bool flying = m_motorsRunning && heightM > kFlyingHeightM;
            // With an old height it could be in the air already.
            view.canTakeOff = heard && !flying && arrivesNow(vehicle->motion, nowUs);
            view.canFly = heard && flying;
            view.canSteer = view.canFly && vehicle->heartbeats.samples().back().modeName == "GUIDED";
            // Worth trying even when nothing is heard: the drone may still hear the station.
            view.canStop = m_motorsRunning;
            view.flyingRoute = m_motorsRunning && vehicle->heartbeats.samples().back().modeName == "AUTO";
        }
        view.heightM = int(std::lround(heightM));
        view.canAim = m_enabled && heard && arrivesNow(vehicle->cameraAngles, nowUs);
        if (const auto &fovs = vehicle->cameraFovs.samples(); !fovs.empty())
            view.viewAngleDeg = int(std::lround(fovs.back().horizontalDeg));
        if (const auto &zooms = vehicle->cameraZooms.samples(); !zooms.empty() && !std::isnan(zooms.back().percent))
            view.zoomPercent = int(std::lround(zooms.back().percent));
        view.zoomNotReported = groundseen::isZoomNotReported(*vehicle);
        if (view.canAim) {
            const CameraAngleSample camera = fromHorizon(*vehicle, vehicle->cameraAngles.samples().back());
            const auto &attitudes = vehicle->attitudes.samples();
            const double headingDeg = camera.yawFromNorth && !attitudes.empty() ? attitudes.back().headingDeg : 0;
            view.cameraPitchDeg = int(std::lround(camera.pitchDeg));
            view.cameraYawDeg = int(std::lround(std::remainder(camera.yawDeg - headingDeg, 360.0)));
        }
    }
    if (m_view == view)
        return;
    m_view = view;
    if (m_steering && !m_view.canSteer)
        release();
    emit changed();
}

// An autopilot that is alone on the link sends little until it is asked, and after a restart it has to be
// asked again.
void DroneCommands::requestMissingData(std::int64_t nowUs)
{
    constexpr std::int64_t pauseUs = 5'000'000;
    constexpr int maxRequests = 3;
    const VehicleData *vehicle = m_link->flight()->vehicle();
    if (!vehicle || !isHeard(*vehicle, nowUs))
        return;
    if (arrivesNow(vehicle->motion, nowUs)) {
        m_positionArrived = true;
    } else if (std::exchange(m_positionArrived, false)) {
        m_requestCount = 0;
        m_nextRequestUs = 0;
    }
    if (m_requestCount >= maxRequests || nowUs < m_nextRequestUs)
        return;
    m_nextRequestUs = nowUs + pauseUs;
    ++m_requestCount;

    const auto request = [this](bool arrives, std::uint32_t messageId, double intervalS) {
        if (!arrives)
            m_link->send(messageIntervalCommand(messageId, intervalS), 0);
    };
    request(arrivesNow(vehicle->motion, nowUs), MAVLINK_MSG_ID_GLOBAL_POSITION_INT, 0.2);
    request(arrivesNow(vehicle->attitudes, nowUs), MAVLINK_MSG_ID_ATTITUDE, 0.2);
    request(arrivesNow(vehicle->batteries, nowUs), MAVLINK_MSG_ID_SYS_STATUS, 1);
    request(arrivesNow(vehicle->gps, nowUs), MAVLINK_MSG_ID_GPS_RAW_INT, 1);
    request(arrivesNow(vehicle->cameraAngles, nowUs), MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS, 0.2);
    request(arrivesNow(vehicle->cameraFovs, nowUs), MAVLINK_MSG_ID_CAMERA_FOV_STATUS, 1);
    // Without it a recording would not show that the camera was zoomed.
    request(arrivesNow(vehicle->cameraZooms, nowUs), MAVLINK_MSG_ID_CAMERA_SETTINGS, 1);
}

void DroneCommands::run(Channel &channel, Action action, std::vector<Command> steps)
{
    if (!m_enabled)
        return;
    // Speeds sent after another command would cancel it.
    if (&channel == &m_flying) {
        endSteering(0);
        m_refusal.clear();
        m_flyingStartedUs = m_lastReceivedUs;
        m_refusedUs = 0;
    }
    channel.action = action;
    channel.runner.start(std::move(steps));
    emit changed();
}

void DroneCommands::takeOff(double heightM)
{
    if (!m_view.canTakeOff || !std::isfinite(heightM) || heightM < kFlyingHeightM)
        return;
    std::vector<Command> steps{setModeCommand(COPTER_MODE_GUIDED)};
    if (!m_motorsRunning)
        steps.push_back(armCommand());
    steps.push_back(takeOffCommand(heightM));
    run(m_flying, Action::TakeOff, std::move(steps));
}

void DroneCommands::flyTo(const QGeoCoordinate &coordinate, double heightM)
{
    if (!m_view.canFly || !coordinate.isValid() || !std::isfinite(heightM) || heightM < kFlyingHeightM)
        return;
    run(m_flying, Action::Fly, {flyToCommand(coordinate.latitude(), coordinate.longitude(), heightM)});
}

void DroneCommands::startRoute()
{
    if (m_view.canTakeOff) {
        // The route begins with a takeoff, but the motors have to run before it starts.
        std::vector<Command> steps{setModeCommand(COPTER_MODE_GUIDED)};
        if (!m_motorsRunning)
            steps.push_back(armCommand());
        steps.push_back(startRouteCommand());
        run(m_flying, Action::StartRoute, std::move(steps));
    } else if (m_view.canFly) {
        run(m_flying, Action::StartRoute, {startRouteCommand()});
    }
}

void DroneCommands::setFenceActive(bool active)
{
    run(m_fence, Action::Fence, {fenceCommand(active)});
}

void DroneCommands::stop()
{
    // Brake needs no pilot, while Loiter follows the sticks of a remote control.
    if (m_view.canStop)
        run(m_flying, Action::Stop, {setModeCommand(COPTER_MODE_BRAKE)});
}

void DroneCommands::returnHome()
{
    if (m_view.canStop)
        run(m_flying, Action::Return, {setModeCommand(COPTER_MODE_RTL)});
}

void DroneCommands::takeControl()
{
    if (m_view.canFly && !m_view.canSteer)
        run(m_flying, Action::TakeControl, {setModeCommand(COPTER_MODE_GUIDED)});
}

void DroneCommands::steer(double forward, double right, double up, double turn)
{
    constexpr double maxClimbMps = 2;
    constexpr double maxTurnDegPerS = 45;
    if (!m_view.canSteer)
        return;
    // The corner of a stick is not faster than its edge.
    const double shrink = std::max(1.0, std::hypot(forward, right));
    m_speeds = {.forwardMps = withoutDeadZone(forward / shrink) * m_steeringSpeedMps,
                .rightMps = withoutDeadZone(right / shrink) * m_steeringSpeedMps,
                .upMps = withoutDeadZone(up) * std::min(maxClimbMps, m_steeringSpeedMps),
                .turnDegPerS = withoutDeadZone(turn) * maxTurnDegPerS};
    m_stopMessagesLeft = 0;
    if (!m_steering) {
        m_steering = true;
        emit steeringChanged();
    }
}

void DroneCommands::release()
{
    if (m_steering)
        endSteering(kStopMessages);
}

void DroneCommands::endSteering(int stopMessages)
{
    m_stopMessagesLeft = stopMessages;
    if (!m_steering)
        return;
    m_steering = false;
    emit steeringChanged();
}

// Runs in the thread of the screen on purpose: if the screen freezes, the drone hears nothing
// more and stops by itself.
void DroneCommands::sendSteering()
{
    if (m_steering) {
        Speeds speeds = m_speeds;
        if (m_view.heightM <= kLowestSteeringM)
            speeds.upMps = std::max(speeds.upMps, 0.0);
        if (m_view.heightM >= m_link->flight()->altitudeLimitM())
            speeds.upMps = std::min(speeds.upMps, 0.0);
        m_link->send(speeds);
    } else if (m_stopMessagesLeft > 0) {
        --m_stopMessagesLeft;
        m_link->send(Speeds{});
    }
}

void DroneCommands::setSteeringSpeedMps(double speedMps)
{
    if (!std::isfinite(speedMps))
        return;
    speedMps = std::clamp(speedMps, 1.0, 10.0);
    if (m_steeringSpeedMps == speedMps)
        return;
    m_steeringSpeedMps = speedMps;
    emit steeringSpeedMpsChanged();
}

void DroneCommands::aimCamera(double pitchDeg, double yawDeg)
{
    if (m_view.canAim && std::isfinite(pitchDeg) && std::isfinite(yawDeg))
        run(m_camera, Action::AimCamera, {aimCameraCommand(pitchDeg, yawDeg)});
}

void DroneCommands::watchPlace(const QGeoCoordinate &coordinate)
{
    if (m_view.canAim && coordinate.isValid()) {
        run(m_camera, Action::AimCamera,
            {watchPlaceCommand(coordinate.latitude(), coordinate.longitude(), 0)});
    }
}

void DroneCommands::zoomCamera(int direction)
{
    direction = std::clamp(direction, -1, 1);
    if ((!m_view.canAim && direction != 0) || direction == m_zoomDirection)
        return;
    m_zoomDirection = direction;
    std::vector<Command> steps{zoomCameraCommand(direction)};
    // The late answer to the start of the zoom looks like the answer to the first of them.
    if (direction == 0)
        steps.push_back(zoomCameraCommand(0));
    run(m_zoom, Action::Zoom, std::move(steps));
}

void DroneCommands::clearStatus()
{
    m_flying = {};
    m_camera = {};
    m_zoom = {};
    m_fence = {};
    m_refusal.clear();
    emit changed();
}

bool DroneCommands::hasFailed() const
{
    return m_flying.hasFailed() || m_camera.hasFailed() || m_zoom.hasFailed() || m_fence.hasFailed();
}

bool DroneCommands::isWaiting() const
{
    return m_flying.runner.state() == CommandState::Waiting || m_fence.runner.state() == CommandState::Waiting;
}

QString DroneCommands::statusText() const
{
    QStringList lines{m_flying.statusText()};
    if (m_flying.runner.state() == CommandState::Rejected && !m_refusal.isEmpty())
        lines = {tr("%1: refused").arg(m_flying.name()), m_refusal, adviceFor(m_refusal)};
    // A camera that turns is an answer by itself.
    if (m_camera.hasFailed())
        lines.append(m_camera.statusText());
    if (m_zoom.hasFailed())
        lines.append(m_zoom.statusText());
    lines.append(m_fence.statusText());
    lines.removeAll(QString());
    return lines.join(QLatin1Char('\n'));
}

bool DroneCommands::Channel::hasFailed() const
{
    return runner.state() == CommandState::Rejected || runner.state() == CommandState::NoAnswer;
}

QString DroneCommands::Channel::name() const
{
    switch (action) {
    case Action::None:
        break;
    case Action::TakeOff:
        return tr("Take off");
    case Action::Fly:
        return tr("Fly to the place");
    case Action::Stop:
        return tr("Stop");
    case Action::Return:
        return tr("Return");
    case Action::TakeControl:
        return tr("Manual control");
    case Action::StartRoute:
        return tr("Fly the route");
    case Action::Fence:
        return tr("Fence");
    case Action::AimCamera:
        return tr("Camera");
    case Action::Zoom:
        return tr("Zoom");
    }
    return {};
}

QString DroneCommands::Channel::statusText() const
{
    const QString name = this->name();
    switch (runner.state()) {
    case CommandState::Idle:
        return {};
    case CommandState::Waiting:
        return tr("%1: waiting for the answer…").arg(name);
    case CommandState::Accepted:
        return tr("%1: accepted").arg(name);
    case CommandState::NoAnswer:
        return tr("%1: no answer from the drone").arg(name);
    case CommandState::Rejected:
        break;
    }
    switch (runner.result()) {
    case MAV_RESULT_TEMPORARILY_REJECTED:
        return tr("%1: refused, not possible right now").arg(name);
    case MAV_RESULT_UNSUPPORTED:
        if (action == Action::Zoom)
            return tr("%1: refused, this camera cannot do it").arg(name);
        return tr("%1: refused, the autopilot does not know this command").arg(name);
    default:
        // The reason comes separately, as a text message.
        return tr("%1: refused, see the messages of the autopilot").arg(name);
    }
}
