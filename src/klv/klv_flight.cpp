// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "klv/klv_flight.h"

#include "core/geo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace groundseen {

namespace {

constexpr double kDegreesPerRadian = 180 / std::numbers::pi;

using Matrix = std::array<std::array<double, 3>, 3>;

Matrix product(const Matrix &a, const Matrix &b)
{
    Matrix result{};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            for (std::size_t i = 0; i < 3; ++i)
                result[row][column] += a[row][i] * b[i][column];
        }
    }
    return result;
}

// Turns by the yaw, then the pitch, then the roll. The axes are forward, right and down.
Matrix rotationOf(double yawDeg, double pitchDeg, double rollDeg)
{
    const auto turn = [](double angleDeg) {
        const double angle = angleDeg / kDegreesPerRadian;
        return std::array{std::cos(angle), std::sin(angle)};
    };
    const auto [cosYaw, sinYaw] = turn(yawDeg);
    const auto [cosPitch, sinPitch] = turn(pitchDeg);
    const auto [cosRoll, sinRoll] = turn(rollDeg);
    const Matrix yaw{{{cosYaw, -sinYaw, 0}, {sinYaw, cosYaw, 0}, {0, 0, 1}}};
    const Matrix pitch{{{cosPitch, 0, sinPitch}, {0, 1, 0}, {-sinPitch, 0, cosPitch}}};
    const Matrix roll{{{1, 0, 0}, {0, cosRoll, -sinRoll}, {0, sinRoll, cosRoll}}};
    return product(product(yaw, pitch), roll);
}

double northAngle(double angleDeg)
{
    const double turned = std::fmod(angleDeg, 360);
    return turned < 0 ? turned + 360 : turned;
}

// Height of the ground above the sea in the middle of the picture.
std::optional<double> groundHeightOf(const KlvTelemetry &telemetry)
{
    if (telemetry.centerHeightM)
        return telemetry.centerHeightM;
    const auto angle = cameraAngleOf(telemetry);
    if (!angle || !telemetry.heightM || !telemetry.slantRangeM)
        return std::nullopt;
    return *telemetry.heightM + *telemetry.slantRangeM * std::sin(angle->pitchDeg / kDegreesPerRadian);
}

// Not every camera writes the speed, but it follows from the way flown in about a second.
double speedAt(const TimeSeries<PositionSample> &positions, std::int64_t timestampUs)
{
    constexpr std::int64_t halfPeriodUs = 500'000;
    if (positions.samples().empty())
        return 0;
    const PositionSample *before = positions.latestAt(timestampUs - halfPeriodUs);
    const PositionSample *after = positions.nextAfter(timestampUs + halfPeriodUs);
    const PositionSample &from = before ? *before : positions.samples().front();
    const PositionSample &to = after ? *after : positions.samples().back();
    const double periodS = double(to.timestampUs - from.timestampUs) / 1e6;
    return periodS > 0 ? distanceM(from, to) / periodS : 0;
}

} // namespace

std::optional<CameraAngleSample> cameraAngleOf(const KlvTelemetry &telemetry)
{
    if (!telemetry.headingDeg || !telemetry.cameraAzimuthDeg || !telemetry.cameraElevationDeg)
        return std::nullopt;
    const Matrix aircraft =
        rotationOf(*telemetry.headingDeg, telemetry.pitchDeg.value_or(0), telemetry.rollDeg.value_or(0));
    const Matrix camera = rotationOf(*telemetry.cameraAzimuthDeg, *telemetry.cameraElevationDeg,
                                     telemetry.cameraRollDeg.value_or(0));
    const Matrix together = product(aircraft, camera);

    CameraAngleSample angle{.timestampUs = telemetry.timestampUs.value_or(0), .yawFromNorth = true};
    angle.pitchDeg = std::asin(std::clamp(-together[2][0], -1.0, 1.0)) * kDegreesPerRadian;
    // Straight down yaw and roll turn around the same axis, so all of it counts as yaw.
    if (std::hypot(together[0][0], together[1][0]) < 1e-6) {
        angle.yawDeg = northAngle(std::atan2(-together[0][1], together[1][1]) * kDegreesPerRadian);
    } else {
        angle.yawDeg = northAngle(std::atan2(together[1][0], together[0][0]) * kDegreesPerRadian);
        angle.rollDeg = std::atan2(together[2][1], together[2][2]) * kDegreesPerRadian;
    }
    return angle;
}

VehicleData vehicleOf(std::span<const KlvTelemetry> telemetry)
{
    VehicleData vehicle;
    std::optional<double> groundHeightM;
    for (const KlvTelemetry &packet : telemetry) {
        groundHeightM = groundHeightOf(packet);
        if (groundHeightM)
            break;
    }

    for (const KlvTelemetry &packet : telemetry) {
        if (!packet.timestampUs)
            continue;
        const std::int64_t timestampUs = *packet.timestampUs;
        if (packet.headingDeg) {
            vehicle.attitudes.append({.timestampUs = timestampUs,
                                      .rollDeg = packet.rollDeg.value_or(0),
                                      .pitchDeg = packet.pitchDeg.value_or(0),
                                      .headingDeg = northAngle(*packet.headingDeg)});
        }
        if (const auto angle = cameraAngleOf(packet))
            vehicle.cameraAngles.append(*angle);
        if (packet.horizontalFovDeg && *packet.horizontalFovDeg > 0)
            vehicle.cameraFovs.append({.timestampUs = timestampUs, .horizontalDeg = *packet.horizontalFovDeg});
        if (packet.latitudeDeg && packet.longitudeDeg) {
            vehicle.positions.append({.timestampUs = timestampUs,
                                      .latitudeDeg = *packet.latitudeDeg,
                                      .longitudeDeg = *packet.longitudeDeg});
        }
    }
    if (!groundHeightM)
        return vehicle;
    for (const KlvTelemetry &packet : telemetry) {
        if (!packet.timestampUs || !packet.heightM)
            continue;
        vehicle.motion.append({.timestampUs = *packet.timestampUs,
                               .altitudeAboveHomeM = *packet.heightM - *groundHeightM,
                               .altitudeAboveSeaM = *packet.heightM,
                               .groundSpeedMps = speedAt(vehicle.positions, *packet.timestampUs)});
    }
    return vehicle;
}

} // namespace groundseen
