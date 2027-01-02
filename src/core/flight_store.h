// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/time_range.h"
#include "core/time_series.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace groundseen {

struct PositionSample {
    std::int64_t timestampUs = 0;
    double latitudeDeg = 0;
    double longitudeDeg = 0;
};

struct MotionSample {
    std::int64_t timestampUs = 0;
    double altitudeAboveHomeM = 0;
    double altitudeAboveSeaM = 0; // NaN when unknown
    double groundSpeedMps = 0;
    double climbMps = 0;
};

struct AttitudeSample {
    std::int64_t timestampUs = 0;
    double rollDeg = 0;
    double pitchDeg = 0;
    double headingDeg = 0; // 0 is north, always in [0, 360)
};

struct BatterySample {
    std::int64_t timestampUs = 0;
    std::optional<int> remainingPercent;
    std::optional<double> voltageV;
};

struct GpsSample {
    std::int64_t timestampUs = 0;
    bool hasFix = false;
    std::optional<int> satelliteCount;
    std::optional<double> horizontalErrorM; // estimated by the receiver
};

// Where the camera points, as reported: see core/camera_angles.h. Pitch is 0 at the horizon and -90
// straight down.
struct CameraAngleSample {
    std::int64_t timestampUs = 0;
    double rollDeg = 0;
    double pitchDeg = 0;
    double yawDeg = 0;
    bool yawFromNorth = false; // otherwise yaw is counted from the heading of the vehicle
};

// What the reported camera angle did at the moments when the drone leaned.
struct CameraLean {
    int keptHorizon = 0;  // it stayed: the angle counts from the horizon
    int movedAgainst = 0; // it changed by the same amount: the angle counts from the body of the drone

    // Where the present lean is measured from.
    std::int64_t sinceUs = 0;
    double leanDeg = 0;
    double pitchDeg = 0;

    // Servos stand still at the end of their way, so they get some of the other votes too.
    [[nodiscard]] bool isFromBody() const { return movedAgainst >= 5 && movedAgainst > keptHorizon; }
};

// Changes when the camera zooms.
struct CameraFovSample {
    std::int64_t timestampUs = 0;
    double horizontalDeg = 0;
};

// How far the camera is zoomed in, from 0 to 100. This is not an angle: what 100 means depends on
// the lens. NaN when only an accepted command says that the zoom has changed.
struct CameraZoomSample {
    std::int64_t timestampUs = 0;
    double percent = 0;
};

// The autopilot took a photo here. The angles in its report are those of the drone.
struct PhotoSample {
    std::int64_t timestampUs = 0;
    double latitudeDeg = 0;
    double longitudeDeg = 0;
    double altitudeAboveHomeM = 0;
};

// Sent once a second.
struct HeartbeatSample {
    std::int64_t timestampUs = 0;
    std::string modeName;
    bool armed = false;
};

enum class MessageLevel { Error, Warning, Info };

// Text that the autopilot sent to the operator.
struct MessageSample {
    std::int64_t timestampUs = 0;
    MessageLevel level = MessageLevel::Info;
    std::string text;
    int partGroup = 0; // long texts arrive in parts with the same non-zero number
};

// Every packet from the autopilot, including types we do not read.
struct PacketSample {
    std::int64_t timestampUs = 0;
    std::uint8_t sequence = 0; // grows by one with every packet sent
};

// Only what matters for sending commands.
enum class VehicleKind { Other, ArduPilotCopter };

struct VehicleData {
    VehicleKind kind = VehicleKind::Other;
    TimeSeries<PositionSample> positions;
    TimeSeries<MotionSample> motion;
    TimeSeries<AttitudeSample> attitudes;
    TimeSeries<BatterySample> batteries;
    TimeSeries<GpsSample> gps;
    TimeSeries<CameraAngleSample> cameraAngles;
    CameraLean cameraLean;
    TimeSeries<CameraFovSample> cameraFovs;
    TimeSeries<CameraZoomSample> cameraZooms;
    TimeSeries<PhotoSample> photos;
    TimeSeries<HeartbeatSample> heartbeats;
    TimeSeries<MessageSample> messages;
    TimeSeries<PacketSample> packets;
    // The recording had no heading, so it is the direction of flight.
    bool headingIsCourse = false;
    // The station was still listening at this moment. Makes silence at the end visible.
    std::int64_t listenedUntilUs = 0;

    // Empty when the vehicle sent nothing we understand.
    [[nodiscard]] std::optional<TimeRange> timeRange() const;
};

// All data of a flight, kept in memory. Vehicles are identified by MAVLink system id.
class FlightStore
{
public:
    [[nodiscard]] VehicleData &vehicle(std::uint32_t systemId) { return m_vehicles[systemId]; }
    [[nodiscard]] const std::map<std::uint32_t, VehicleData> &vehicles() const { return m_vehicles; }

    // The vehicle to show when there is only room for one: the one with the most
    // position data. Returns nullptr when the store is empty.
    [[nodiscard]] const VehicleData *mainVehicle() const;

private:
    std::map<std::uint32_t, VehicleData> m_vehicles;
};

} // namespace groundseen
