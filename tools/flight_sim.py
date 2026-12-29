# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later
"""Simulates a survey flight. Saves it as a MAVLink telemetry log (.tlog) or sends it over UDP.

The flight contains known problems, so tests can check that all of them are found.
The same arguments always produce the same file.
"""

import argparse
import math
import os
import socket
import struct
import time
from dataclasses import dataclass
from datetime import datetime, timezone

os.environ["MAVLINK20"] = "1"
from pymavlink.dialects.v20 import ardupilotmega as mavlink  # noqa: E402

START_US = int(datetime(2026, 5, 12, 10, 30, tzinfo=timezone.utc).timestamp()) * 1_000_000
STEP_S = 0.25
DURATION_S = 1122

# Default start position of the ArduPilot simulator.
HOME_LAT_DEG = -35.3633
HOME_LON_DEG = 149.1652
HOME_ALTITUDE_M = 584.0
M_PER_DEG_LAT = 111_320.0
M_PER_DEG_LON = M_PER_DEG_LAT * math.cos(math.radians(HOME_LAT_DEG))

# Time in seconds, metres east and north of home, metres above home.
WAYPOINTS = [
    (0, 0, 0, 0), (45, 0, 0, 50), (123, -210, -100, 50),
    (263, 210, -100, 50), (276, 210, -60, 50), (416, -210, -60, 50), (429, -210, -20, 50),
    (480, -57, -20, 50), (510, 33, -20, 125), (530, 93, -20, 125), (560, 183, -20, 50),
    (569, 210, -20, 50), (582, 210, 20, 50), (722, -210, 20, 50), (735, -210, 60, 50),
    (875, 210, 60, 50), (888, 210, 100, 50), (936, 66, 100, 50),
    (1040, 0, 0, 50), (1122, 0, 0, 0),
]

# Planted problems, seconds from the start: first moment included, last one excluded.
GPS_LOST_S = (252, 258)
LINK_LOST_S = (700, 710)
LINK_WEAK_S = (820, 850)  # every third packet is lost
GPS_ROUGH_S = (240, 264)  # position error grows from 0.8 to 3 metres
# The camera looks at the horizon and leaves a gap of about 73 x 33 m around 130 m east, 60 m north.
CAMERA_RAISED_S = (832, 865)
CAMERA_FOV_DEG = 50.0
CAMERA_ASPECT = 16 / 9
MODES = [(0, mavlink.COPTER_MODE_GUIDED), (45, mavlink.COPTER_MODE_AUTO), (936, mavlink.COPTER_MODE_RTL)]
STATUS_TEXTS = {
    254: (mavlink.MAV_SEVERITY_CRITICAL, b"EKF variance"),
    930: (mavlink.MAV_SEVERITY_WARNING, b"Battery 1 is low"),
}


@dataclass
class State:
    lat_deg: float
    lon_deg: float
    height_m: float
    speed_north_mps: float
    speed_east_mps: float
    climb_mps: float
    heading_deg: float
    battery_percent: float
    battery_v: float
    gps_lost: bool
    gps_error_m: float
    camera_pitch_deg: float
    mode: int


def is_within(period, time_s):
    return period[0] <= time_s < period[1]


def state_at(time_s):
    gps_lost = is_within(GPS_LOST_S, time_s)
    # The autopilot keeps reporting the last known position until GPS returns.
    known_s = GPS_LOST_S[0] if gps_lost else time_s
    start, end = next(pair for pair in zip(WAYPOINTS, WAYPOINTS[1:]) if known_s <= pair[1][0])
    leg_s = end[0] - start[0]
    east, north, height = (a + (b - a) * (known_s - start[0]) / leg_s for a, b in zip(start[1:], end[1:]))
    speed_east, speed_north, climb = ((b - a) / leg_s for a, b in zip(start[1:], end[1:]))
    battery_percent = 100 - 82 * time_s / 930
    return State(
        lat_deg=HOME_LAT_DEG + north / M_PER_DEG_LAT,
        lon_deg=HOME_LON_DEG + east / M_PER_DEG_LON,
        height_m=height,
        speed_north_mps=speed_north,
        speed_east_mps=speed_east,
        climb_mps=climb,
        heading_deg=math.degrees(math.atan2(speed_east, speed_north)) % 360,
        battery_percent=battery_percent,
        battery_v=13.2 + 3.6 * battery_percent / 100,
        gps_lost=gps_lost,
        gps_error_m=3.0 if is_within(GPS_ROUGH_S, time_s) else 0.8,
        camera_pitch_deg=0.0 if is_within(CAMERA_RAISED_S, time_s) else -90.0,
        mode=next(mode for start_s, mode in reversed(MODES) if time_s >= start_s),
    )


def vertical_fov_deg(horizontal_deg):
    return math.degrees(2 * math.atan(math.tan(math.radians(horizontal_deg) / 2) / CAMERA_ASPECT))


def camera_messages(time_s, state):
    """ArduPilot reports the gimbal and the camera itself, on behalf of simple devices."""
    boot_ms = int(time_s * 1000)
    half_pitch = math.radians(state.camera_pitch_deg) / 2
    messages = []
    if time_s % 0.5 == 0:
        # The camera turns together with the vehicle: yaw is zero in the vehicle frame.
        flags = (mavlink.GIMBAL_DEVICE_FLAGS_ROLL_LOCK | mavlink.GIMBAL_DEVICE_FLAGS_PITCH_LOCK
                 | mavlink.GIMBAL_DEVICE_FLAGS_YAW_IN_VEHICLE_FRAME)
        messages.append(mavlink.MAVLink_gimbal_device_attitude_status_message(
            0, 0, boot_ms, flags, [math.cos(half_pitch), 0.0, math.sin(half_pitch), 0.0],
            0.0, 0.0, 0.0, 0, 0.0, 0.0, 1))
    if time_s % 5 == 0:
        unknown = 2**31 - 1
        messages.append(mavlink.MAVLink_camera_fov_status_message(
            boot_ms, unknown, unknown, unknown, unknown, unknown, unknown, [1.0, 0.0, 0.0, 0.0],
            CAMERA_FOV_DEG, vertical_fov_deg(CAMERA_FOV_DEG)))
    return messages


def photo_message(time_s, state, number):
    """ArduPilot reports every photo with its own place and the angles of the drone."""
    return mavlink.MAVLink_camera_feedback_message(
        START_US + int(time_s * 1_000_000), 0, 0, number, round(state.lat_deg * 1e7), round(state.lon_deg * 1e7),
        HOME_ALTITUDE_M + state.height_m, state.height_m, 0.0, 0.0, state.heading_deg, 0.0,
        mavlink.CAMERA_FEEDBACK_PHOTO, number)


def vehicle_messages(time_s, photo_step_s=0):
    """Returns the messages that the vehicle sends at this moment."""
    state = state_at(time_s)
    boot_ms = int(time_s * 1000)
    lat, lon = round(state.lat_deg * 1e7), round(state.lon_deg * 1e7)
    altitude_mm = round((HOME_ALTITUDE_M + state.height_m) * 1000)
    ground_speed = math.hypot(state.speed_north_mps, state.speed_east_mps)
    yaw_rad = math.remainder(math.radians(state.heading_deg), math.tau)

    messages = [
        mavlink.MAVLink_attitude_message(boot_ms, 0.0, -0.02 * ground_speed, yaw_rad, 0.0, 0.0, 0.0),
        mavlink.MAVLink_global_position_int_message(
            boot_ms, lat, lon, altitude_mm, round(state.height_m * 1000),
            round(state.speed_north_mps * 100), round(state.speed_east_mps * 100),
            round(-state.climb_mps * 100), round(state.heading_deg * 100) % 36000),
    ]
    if time_s % 1 == 0:
        messages += [
            mavlink.MAVLink_heartbeat_message(
                mavlink.MAV_TYPE_QUADROTOR, mavlink.MAV_AUTOPILOT_ARDUPILOTMEGA,
                mavlink.MAV_MODE_FLAG_CUSTOM_MODE_ENABLED | mavlink.MAV_MODE_FLAG_SAFETY_ARMED,
                state.mode, mavlink.MAV_STATE_ACTIVE, 3),
            mavlink.MAVLink_gps_raw_int_message(
                boot_ms * 1000,
                mavlink.GPS_FIX_TYPE_NO_FIX if state.gps_lost else mavlink.GPS_FIX_TYPE_3D_FIX,
                lat, lon, altitude_mm,
                9999 if state.gps_lost else 80, 9999 if state.gps_lost else 120,
                round(ground_speed * 100), round(state.heading_deg * 100) % 36000,
                0 if state.gps_lost else 14,
                h_acc=0 if state.gps_lost else round(state.gps_error_m * 1000)),
            mavlink.MAVLink_vfr_hud_message(
                ground_speed, ground_speed, round(state.heading_deg) % 360, 45,
                HOME_ALTITUDE_M + state.height_m, state.climb_mps),
            mavlink.MAVLink_sys_status_message(
                0, 0, 0, 350, round(state.battery_v * 1000), 1500, round(state.battery_percent),
                0, 0, 0, 0, 0, 0),
        ]
    messages += camera_messages(time_s, state)
    if photo_step_s and state.mode == mavlink.COPTER_MODE_AUTO and time_s % photo_step_s == 0:
        messages.append(photo_message(time_s, state, int(time_s / photo_step_s)))
    if time_s in STATUS_TEXTS:
        messages.append(mavlink.MAVLink_statustext_message(*STATUS_TEXTS[time_s]))
    return messages


def encode(sender, message):
    packet = message.pack(sender)
    sender.seq = (sender.seq + 1) % 256
    return packet


def vehicle_packets(vehicle, time_s, photo_step_s=0):
    """Returns the packets of this moment that are not lost on the way."""
    packets = []
    for message in vehicle_messages(time_s, photo_step_s):
        packet = encode(vehicle, message)
        vehicle.sent_count += 1
        weak = is_within(LINK_WEAK_S, time_s) and vehicle.sent_count % 3 == 0
        # Lost packets still use up sequence numbers.
        if not weak and not is_within(LINK_LOST_S, time_s):
            packets.append(packet)
    return packets


def new_vehicle():
    vehicle = mavlink.MAVLink(None, srcSystem=1, srcComponent=mavlink.MAV_COMP_ID_AUTOPILOT1)
    vehicle.sent_count = 0
    return vehicle


def send_udp(address, speed, start_s, photo_step_s=0):
    """Sends the flight in real time, or faster, until it ends or Ctrl+C is pressed."""
    vehicle = new_vehicle()
    target = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    begin = time.monotonic()
    for step in range(int(start_s / STEP_S), int(DURATION_S / STEP_S) + 1):
        time_s = step * STEP_S
        time.sleep(max(0.0, begin + (time_s - start_s) / speed - time.monotonic()))
        for packet in vehicle_packets(vehicle, time_s, photo_step_s):
            target.sendto(packet, address)


def write_tlog(path, photo_step_s=0):
    vehicle = new_vehicle()
    # Real logs also contain the heartbeat of the ground station itself.
    station = mavlink.MAVLink(None, srcSystem=255, srcComponent=mavlink.MAV_COMP_ID_MISSIONPLANNER)

    count = 0
    with open(path, "wb") as log:
        for step in range(int(DURATION_S / STEP_S) + 1):
            time_s = step * STEP_S
            packets = []
            if time_s % 1 == 0:
                heartbeat = mavlink.MAVLink_heartbeat_message(
                    mavlink.MAV_TYPE_GCS, mavlink.MAV_AUTOPILOT_INVALID, 0, 0, mavlink.MAV_STATE_ACTIVE, 3)
                packets.append(encode(station, heartbeat))
            packets += vehicle_packets(vehicle, time_s, photo_step_s)
            for i, packet in enumerate(packets):
                # Each packet is preceded by its receive time: Unix microseconds, big-endian.
                log.write(struct.pack(">Q", START_US + int(time_s * 1_000_000) + i * 1000))
                log.write(packet)
            count += len(packets)
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("output", nargs="?", help="path of the .tlog file to create")
    parser.add_argument("--udp", metavar="HOST:PORT", help="send the flight to a ground station instead")
    parser.add_argument("--speed", type=float, default=1, help="how many times faster than real time to send")
    parser.add_argument("--start", type=float, default=0, metavar="S", help="second of the flight to begin with")
    parser.add_argument("--photos", type=float, default=0, metavar="S",
                        help="report a photo every so many seconds of the survey, for example 5")
    args = parser.parse_args()
    if bool(args.output) == bool(args.udp):
        parser.error("give either a file or --udp")
    if args.udp:
        host, port = args.udp.rsplit(":", 1)
        print(f"Sending to {args.udp}, Ctrl+C to stop")
        try:
            send_udp((host, int(port)), args.speed, args.start, args.photos)
        except KeyboardInterrupt:
            pass
        return
    count = write_tlog(args.output, args.photos)
    print(f"{args.output}: {count} messages, {DURATION_S} s, {os.path.getsize(args.output) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
