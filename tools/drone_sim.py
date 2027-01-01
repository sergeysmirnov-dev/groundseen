# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later
"""A small simulated copter that obeys commands, for trying GroundSeen without ArduPilot.

It understands the commands of the program and moves in straight lines. It knows nothing
about wind, inertia or failsafes, so it says nothing about how a real drone behaves.
"""

import argparse
import math
import os
import socket
import time

from flight_sim import HOME_ALTITUDE_M, HOME_LAT_DEG, HOME_LON_DEG, M_PER_DEG_LAT, M_PER_DEG_LON, encode

os.environ["MAVLINK20"] = "1"
from pymavlink.dialects.v20 import ardupilotmega as mavlink  # noqa: E402

STEP_S = 0.1
SPEED_MPS = 8.0
CLIMB_MPS = 2.5
GIMBAL_DEG_PER_S = 40.0
FLIGHT_TIME_S = 1500  # of a full battery
CAMERA_FOV_DEG = 60.0
CAMERA_MAX_ZOOM = 10.0
SPEEDS_TIMEOUT_S = 3.0  # as in ArduPilot by default


def moved(value, goal, step):
    return goal if abs(goal - value) <= step else value + math.copysign(step, goal - value)


class Copter:
    def __init__(self, refuse):
        self.link = mavlink.MAVLink(None, srcSystem=1, srcComponent=mavlink.MAV_COMP_ID_AUTOPILOT1)
        self.link.robust_parsing = True
        self.refuse = refuse
        self.mode = mavlink.COPTER_MODE_LOITER
        self.armed = False
        self.east_m = self.north_m = self.height_m = 0.0
        self.heading_deg = 0.0
        self.velocity = (0.0, 0.0, 0.0)  # east, north, up
        self.goal = None  # east, north, height
        self.speeds = None  # forward, right, up, turn; replaces the goal
        self.speeds_age_s = 0.0
        self.camera_pitch_deg = self.camera_yaw_deg = 0.0
        self.camera_goal = (-90.0, 0.0)  # pitch from the horizon, yaw from the nose
        self.camera_target = None  # east, north, height of a place to look at
        self.zoom = 1.0
        self.zoom_direction = 0.0
        self.battery_percent = 100.0
        self.lists = {mavlink.MAV_MISSION_TYPE_MISSION: [], mavlink.MAV_MISSION_TYPE_FENCE: []}
        self.incoming = None  # type, number of items, items
        self.current = 1  # item of the route, 0 is home
        self.speed_mps = SPEED_MPS
        self.fence_on = False
        self.out = []

    def say(self, text, severity=mavlink.MAV_SEVERITY_INFO):
        self.out.append(mavlink.MAVLink_statustext_message(severity, text.encode()))

    def place_of(self, message):
        return ((message.y / 1e7 - HOME_LON_DEG) * M_PER_DEG_LON,
                (message.x / 1e7 - HOME_LAT_DEG) * M_PER_DEG_LAT, message.z)

    def handle(self, message):
        if message.get_type().startswith("MISSION_"):
            self.exchange_plan(message)
        if message.get_type() == "SET_POSITION_TARGET_LOCAL_NED":
            self.take_speeds(message)
        if message.get_type() not in ("COMMAND_LONG", "COMMAND_INT"):
            return
        ok = mavlink.MAV_RESULT_ACCEPTED
        result = mavlink.MAV_RESULT_FAILED if self.refuse else self.execute(message)
        print(f"command {message.command}: {'accepted' if result == ok else f'refused ({result})'}", flush=True)
        self.out.append(mavlink.MAVLink_command_ack_message(
            message.command, result, 0, 0, message.get_srcSystem(), message.get_srcComponent()))

    def take_speeds(self, message):
        body_frames = (mavlink.MAV_FRAME_BODY_NED, mavlink.MAV_FRAME_BODY_OFFSET_NED)
        if not self.armed or self.refuse or self.mode != mavlink.COPTER_MODE_GUIDED or self.height_m < 0.5 \
                or message.type_mask != 1479 or message.coordinate_frame not in body_frames:
            return
        if self.speeds is None:
            print("speeds: started", flush=True)
        self.goal = None
        self.speeds = (message.vx, message.vy, -message.vz, message.yaw_rate)
        self.speeds_age_s = 0.0

    def fly_by_speeds(self, dt):
        self.speeds_age_s += dt
        if self.speeds_age_s > SPEEDS_TIMEOUT_S or self.mode != mavlink.COPTER_MODE_GUIDED or self.goal:
            print("speeds: ended", flush=True)
            self.speeds = None
            return
        forward, right, up, turn = self.speeds
        self.heading_deg = (self.heading_deg + math.degrees(turn) * dt) % 360
        heading = math.radians(self.heading_deg)
        self.east_m += (forward * math.sin(heading) + right * math.cos(heading)) * dt
        self.north_m += (forward * math.cos(heading) - right * math.sin(heading)) * dt
        self.height_m = max(0.0, self.height_m + up * dt)

    # The station sends a list or asks for one. Items go one by one, on request.
    def exchange_plan(self, message):
        kind, mission_type = message.get_type(), message.mission_type
        station = message.get_srcSystem(), message.get_srcComponent()
        if mission_type not in self.lists:
            return
        stored = self.lists[mission_type]

        def finish(result):
            print(f"list {mission_type}: {len(self.lists[mission_type])} items, result {result}", flush=True)
            self.out.append(mavlink.MAVLink_mission_ack_message(*station, result, mission_type))

        if kind == "MISSION_COUNT":
            if self.refuse:
                finish(mavlink.MAV_MISSION_DENIED)
                return
            self.incoming = (mission_type, message.count, [])
        elif kind == "MISSION_ITEM_INT" and self.incoming and message.seq == len(self.incoming[2]):
            self.incoming[2].append(message)
        elif kind == "MISSION_REQUEST_LIST":
            self.out.append(mavlink.MAVLink_mission_count_message(*station, len(stored), mission_type))
        elif kind == "MISSION_REQUEST_INT" and message.seq < len(stored):
            item = stored[message.seq]
            self.out.append(mavlink.MAVLink_mission_item_int_message(
                *station, item.seq, item.frame, item.command, 0, 1, item.param1, item.param2, item.param3,
                item.param4, item.x, item.y, item.z, mission_type))
        if kind in ("MISSION_COUNT", "MISSION_ITEM_INT") and self.incoming:
            count, items = self.incoming[1:]
            if len(items) < count:
                self.out.append(mavlink.MAVLink_mission_request_int_message(*station, len(items), mission_type))
                return
            self.lists[mission_type] = items
            self.incoming = None
            if mission_type == mavlink.MAV_MISSION_TYPE_MISSION:
                self.current = 1
            finish(mavlink.MAV_MISSION_ACCEPTED)

    def follow_route(self):
        route = self.lists[mavlink.MAV_MISSION_TYPE_MISSION]
        here = (self.east_m, self.north_m)
        while self.current < len(route):
            item = route[self.current]
            if item.command == mavlink.MAV_CMD_NAV_TAKEOFF:
                self.goal = (*here, max(self.height_m, item.z))
            elif item.command == mavlink.MAV_CMD_NAV_WAYPOINT:
                self.goal = self.place_of(item)
            elif item.command == mavlink.MAV_CMD_DO_CHANGE_SPEED:
                self.speed_mps = item.param2
                self.current += 1
                continue
            elif item.command == mavlink.MAV_CMD_NAV_RETURN_TO_LAUNCH:
                self.start_return()
                return
            if math.dist(self.goal, (*here, self.height_m)) > 0.5:
                return
            self.say(f"Reached command #{self.current}")
            self.current += 1

    def start_return(self):
        self.mode = mavlink.COPTER_MODE_RTL
        self.goal = (0.0, 0.0, max(self.height_m, 15.0))

    def is_inside_fence(self):
        corners = [self.place_of(item) for item in self.lists[mavlink.MAV_MISSION_TYPE_FENCE]]
        inside = False
        for (e1, n1, _), (e2, n2, _) in zip(corners, corners[-1:] + corners[:-1]):
            if (n1 > self.north_m) != (n2 > self.north_m) \
                    and self.east_m < e1 + (e2 - e1) * (self.north_m - n1) / (n2 - n1):
                inside = not inside
        return inside

    def execute(self, message):
        accepted, failed = mavlink.MAV_RESULT_ACCEPTED, mavlink.MAV_RESULT_FAILED
        command = message.command
        if command == mavlink.MAV_CMD_DO_SET_MODE:
            self.mode = int(message.param2)
            self.goal = None
            if self.mode == mavlink.COPTER_MODE_RTL:
                self.start_return()
        elif command == mavlink.MAV_CMD_COMPONENT_ARM_DISARM:
            if message.param1 == 1 and self.mode != mavlink.COPTER_MODE_GUIDED:
                self.say("Arm: mode not armable", mavlink.MAV_SEVERITY_CRITICAL)
                return failed
            self.armed = message.param1 == 1
            self.say("Arming motors" if self.armed else "Disarming motors")
        elif command == mavlink.MAV_CMD_NAV_TAKEOFF:
            if not self.armed or self.mode != mavlink.COPTER_MODE_GUIDED or self.height_m > 0.5:
                return failed
            self.goal = (self.east_m, self.north_m, message.param7)
        elif command == mavlink.MAV_CMD_MISSION_START:
            route = self.lists[mavlink.MAV_MISSION_TYPE_MISSION]
            if not self.armed or len(route) < 2:
                self.say("Mode change to AUTO failed: init failed", mavlink.MAV_SEVERITY_WARNING)
                return failed
            self.mode = mavlink.COPTER_MODE_AUTO
            if self.current >= len(route) or self.height_m < 0.5:
                self.current = 1
        elif command == mavlink.MAV_CMD_DO_FENCE_ENABLE:
            if message.param1 == 1 and not self.lists[mavlink.MAV_MISSION_TYPE_FENCE]:
                return failed
            self.fence_on = message.param1 == 1
        elif command == mavlink.MAV_CMD_DO_REPOSITION:
            if not self.armed:
                return failed
            self.mode = mavlink.COPTER_MODE_GUIDED
            self.goal = self.place_of(message)
        elif command == mavlink.MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW:
            self.camera_target = None
            self.camera_goal = (message.param1, message.param2)
        elif command == mavlink.MAV_CMD_DO_SET_ROI_LOCATION:
            self.camera_target = self.place_of(message)
        elif command == mavlink.MAV_CMD_DO_SET_ROI_NONE:
            self.camera_target = None
            self.camera_goal = (-90.0, 0.0)
        elif command == mavlink.MAV_CMD_SET_CAMERA_ZOOM:
            if message.param1 != mavlink.ZOOM_TYPE_CONTINUOUS:
                return mavlink.MAV_RESULT_UNSUPPORTED
            self.zoom_direction = message.param2
        elif command != mavlink.MAV_CMD_SET_MESSAGE_INTERVAL:
            return mavlink.MAV_RESULT_UNSUPPORTED
        return accepted

    def move(self, dt):
        before = (self.east_m, self.north_m, self.height_m)
        if self.armed and self.mode == mavlink.COPTER_MODE_AUTO:
            self.follow_route()
        if self.armed and self.fence_on and self.mode != mavlink.COPTER_MODE_RTL and not self.is_inside_fence():
            self.say("Fence breached", mavlink.MAV_SEVERITY_WARNING)
            self.start_return()
        if self.speeds and self.armed:
            self.fly_by_speeds(dt)
        if self.goal and self.armed:
            east, north, height = self.goal
            self.height_m = moved(self.height_m, height, CLIMB_MPS * dt)
            distance = math.hypot(east - self.east_m, north - self.north_m)
            if distance > 0.01 and self.height_m > 1:
                part = min(1.0, self.speed_mps * dt / distance)
                self.heading_deg = math.degrees(math.atan2(east - self.east_m, north - self.north_m)) % 360
                self.east_m += (east - self.east_m) * part
                self.north_m += (north - self.north_m) * part
            elif self.mode == mavlink.COPTER_MODE_RTL and distance <= 0.01:
                self.goal = (east, north, 0.0)
                if self.height_m <= 0:
                    self.armed = False
                    self.goal = None
                    self.say("Disarming motors")
        self.velocity = tuple((a - b) / dt for a, b in
                              zip((self.east_m, self.north_m, self.height_m), before))
        if self.armed:
            self.battery_percent = max(0.0, self.battery_percent - 100 * dt / FLIGHT_TIME_S)

        pitch, yaw = self.camera_goal
        if self.camera_target:
            east, north, height = (a - b for a, b in
                                   zip(self.camera_target, (self.east_m, self.north_m, self.height_m)))
            pitch = max(-90.0, min(30.0, math.degrees(math.atan2(height, math.hypot(east, north)))))
            yaw = math.remainder(math.degrees(math.atan2(east, north)) - self.heading_deg, 360)
        self.camera_pitch_deg = moved(self.camera_pitch_deg, pitch, GIMBAL_DEG_PER_S * dt)
        # From the widest view to the closest one in about five seconds.
        self.zoom = max(1.0, min(CAMERA_MAX_ZOOM, self.zoom * math.exp(self.zoom_direction * dt / 2)))
        turn = math.remainder(yaw - self.camera_yaw_deg, 360)
        self.camera_yaw_deg = math.remainder(self.camera_yaw_deg + moved(0.0, turn, GIMBAL_DEG_PER_S * dt), 360)

    def report(self, step):
        boot_ms = round(step * STEP_S * 1000)
        speed = math.hypot(*self.velocity[:2])
        lat = round((HOME_LAT_DEG + self.north_m / M_PER_DEG_LAT) * 1e7)
        lon = round((HOME_LON_DEG + self.east_m / M_PER_DEG_LON) * 1e7)
        altitude_mm = round((HOME_ALTITUDE_M + self.height_m) * 1000)
        if step % 2 == 0:
            yaw = math.remainder(math.radians(self.heading_deg), math.tau)
            half_pitch, half_yaw = math.radians(self.camera_pitch_deg) / 2, math.radians(self.camera_yaw_deg) / 2
            quaternion = [math.cos(half_yaw) * math.cos(half_pitch), -math.sin(half_yaw) * math.sin(half_pitch),
                          math.cos(half_yaw) * math.sin(half_pitch), math.sin(half_yaw) * math.cos(half_pitch)]
            self.out += [
                mavlink.MAVLink_attitude_message(boot_ms, 0.0, -0.02 * speed, yaw, 0.0, 0.0, 0.0),
                mavlink.MAVLink_global_position_int_message(
                    boot_ms, lat, lon, altitude_mm, round(self.height_m * 1000), round(self.velocity[1] * 100),
                    round(self.velocity[0] * 100), round(-self.velocity[2] * 100),
                    round(self.heading_deg * 100) % 36000),
                mavlink.MAVLink_gimbal_device_attitude_status_message(
                    0, 0, boot_ms, mavlink.GIMBAL_DEVICE_FLAGS_YAW_IN_VEHICLE_FRAME, quaternion,
                    0.0, 0.0, 0.0, 0, 0.0, 0.0, 1),
            ]
        if step % 10 == 0:
            width = math.tan(math.radians(CAMERA_FOV_DEG) / 2) / self.zoom
            unknown = 2**31 - 1
            armed_flag = mavlink.MAV_MODE_FLAG_SAFETY_ARMED if self.armed else 0
            self.out += [
                mavlink.MAVLink_heartbeat_message(
                    mavlink.MAV_TYPE_QUADROTOR, mavlink.MAV_AUTOPILOT_ARDUPILOTMEGA,
                    mavlink.MAV_MODE_FLAG_CUSTOM_MODE_ENABLED | armed_flag, self.mode,
                    mavlink.MAV_STATE_ACTIVE if self.armed else mavlink.MAV_STATE_STANDBY, 3),
                mavlink.MAVLink_gps_raw_int_message(
                    boot_ms * 1000, mavlink.GPS_FIX_TYPE_3D_FIX, lat, lon, altitude_mm, 80, 120,
                    round(speed * 100), round(self.heading_deg * 100) % 36000, 15, h_acc=700),
                mavlink.MAVLink_sys_status_message(
                    0, 0, 0, 200, round(13200 + 36 * self.battery_percent), 1500, round(self.battery_percent),
                    0, 0, 0, 0, 0, 0),
                mavlink.MAVLink_camera_fov_status_message(
                    boot_ms, unknown, unknown, unknown, unknown, unknown, unknown, [1.0, 0.0, 0.0, 0.0],
                    math.degrees(2 * math.atan(width)), math.degrees(2 * math.atan(width * 9 / 16))),
            ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--udp", metavar="HOST:PORT", default="127.0.0.1:14550", help="where GroundSeen listens")
    parser.add_argument("--refuse", action="store_true", help="refuse every command")
    args = parser.parse_args()
    host, port = args.udp.rsplit(":", 1)
    station = (host, int(port))
    channel = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    channel.bind(("", 0))
    channel.setblocking(False)

    copter = Copter(args.refuse)
    print(f"Sending to {args.udp}, Ctrl+C to stop", flush=True)
    begin = time.monotonic()
    step = 0
    while True:
        try:
            while True:
                for message in copter.link.parse_buffer(channel.recv(2048)) or []:
                    copter.handle(message)
        except BlockingIOError:
            pass
        except ConnectionResetError:
            pass  # nobody listens yet
        copter.move(STEP_S)
        copter.report(step)
        for message in copter.out:
            channel.sendto(encode(copter.link, message), station)
        copter.out.clear()
        step += 1
        time.sleep(max(0.0, begin + step * STEP_S - time.monotonic()))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
