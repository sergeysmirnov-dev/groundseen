# Changelog

What changed for the user in each version. The latest version is at the top.

## Unreleased

### Changed

- The panels are divided into groups, from what is set up first to what comes next. The camera settings are folded when
  the log has them.
- The main buttons have icons. In a narrow window all of them stay visible.
- The points of a route can be moved only while the tab “Plan” is open.
- The whole track stays visible when the video is opened or closed next to the map, unless the map was moved by hand.
- Manual control works with the keyboard too: W, A, S, D move, Q and E turn, C and Z change the height, the space bar
  stops the drone. Every direction is written on its stick.
- The tabs are a column of icons at the left edge. A click on the open tab hides its page: the map and the video get larger.
- The panels are more compact. The actions with a video are in one row, and those that do not fit are in the menu “More”. How much is not watched yet is always shown above the picture.

### Added

- Live flight over UDP: the same screen, map and charts grow with the flight, every flight is recorded.
- Live video of the camera during a flight: RTSP, RTMP or a transport stream over UDP. It is recorded, and any moment can be
  watched again while the camera goes on. After a break the program connects again by itself. A picture that stands still
  is marked as an old one.
- Geo-referenced video next to the map, on the same time line. It is lined up with the flight by its telemetry, by the time
  in the file or by hand.
- Several videos for one flight: the time cursor chooses the one to show.
- The map shows the area that the videos cover, and the coverage check can count only the time that has a video. In the
  list of moments of a place those with a video are marked.
- The program remembers which parts of a video were played. A button leads to the next part that nobody has watched, and
  the coverage check can count only the watched ones. Then the map darkens what was filmed but not watched. One video or
  all of them can be marked as not watched again.
- Click the picture to find the place on the map. A selected place is marked in the picture.
- A flight can be opened from its video alone: with telemetry inside the video or with the `.srt` file of a DJI drone.
- A video without any telemetry can be opened too, to look for people in it. Nothing is shown on the map then.
- Hints for a search, experimental: places in a video where there may be a person, on the map, on the time line, in the
  picture and in a list to check. Works on this computer without internet, also while the camera films, with a drone or without one.
- Hints close together are one sign with a number on the map and one group in the list, so a crowd does not hide
  somebody who is alone. Hints and groups stay where they are while the search goes on.
- While an earlier moment of a live flight is on the screen, the readings are marked as past ones, and the map shows where
  the drone is now.
- A warning when the disk has room for less than half an hour of video, and the size of all recordings in the window for
  connecting.
- People and clues that were found in a video have their own signs on the map.
- The picture of a video can be enlarged with the mouse wheel, and the marks over it can be hidden.
- Pictures from the video with coordinates, one or a series over the site, for programs that build maps.
- Coverage is calculated during the flight.
- Warnings of a live flight stay until they are closed.
- Commands for copters with ArduPilot: take off, fly the route, fly to a place, stop, return. Off by default. When the
  drone refuses, the reason is shown next to the buttons.
- Camera control: angles, straight down, zoom, keep looking at a place.
- Manual control with two sticks on the screen. The drone stops when they are released or the window loses the focus.
- Map from a folder with tiles, for work without internet.
- Route: draw it on the map, send it to a copter, read it back and fly it. The plan is checked against the fence
  and the height limit. The ways from the takeoff place and back are shown, counted and checked too.
- Fence: an area that the drone must not leave.
- Route over a site: parallel strips for the camera and the detail you need.
- Route over the gaps only, to film again what was missed.
- Several flights over one site are counted together, also during a live flight. A place shows the moments of all of
  them.
- If the drone reported its photos, only they count in the coverage check, and a place shows on how many of them it is.
- Comparison of a flight with the plan: points reached and missed, the farthest place, time outside the fence.
- Ground heights for the coverage check and for the height of a route above the ground. They are loaded from the internet
  for the area of the flight, or read from elevation files (`.hgt`).
- The height limit is checked above the ground below the drone when its height is known, not only above the takeoff
  point. The readings show the height above the ground too.
- Lines and areas on the map: measure a distance, mark a road or a field, make a route along a line or over an area.
- Exchange of routes, areas, lines and markers with other programs as GeoJSON and KML.

### Changed

- Times are always written with hours, 0:12:31. Under the mouse the lists of events and messages show the time of day too.
- Lists and panels that do not fit show a scroll bar all the time, and a list stays where it was scrolled during a live flight.
- The time line explains its video row under the mouse: the white bar is the recorded video, the blue line is what was watched.
- Answers of the drone have colors: blue while it is working, green when it is done, orange when something went wrong.
- Markers, lines and areas are together on the tab "Objects". Names of markers are written on the map.
- A click on an event or a marker on the map moves only the time. The map stays where it is.
- "Limits…" moved to the menu.
- Losing the link at the very end of a flight is reported when the motors were still running.
- Notes are now found by the beginning of a log. Sites and markers saved by version 0.2.0 are not picked up.

### Fixed

- The filmed area was shifted while a drone with a servo gimbal was leaning in flight: ArduPilot reports the angles of such a
  camera from the body of the drone. The angles on the screen are now those that were set, too.
- The frame of the camera on the map had a wrong shape until the heights of the ground were loaded.
- Charts are drawn many times faster.
- The field with the size of the video shows the size in use. After a restart or a change of the language it could show
  another one.

## 0.2.0

### Added

- Coverage check: outline a site and see what was filmed with the required detail, what was filmed with less
  and what was never in the frame, with a list of gaps.
- Click a place on the map to see every moment when it was in the frame.
- Markers with a name and a note, tied to a moment of the flight.
- Coverage of the site and markers in the PDF report.
- Track colored by altitude, speed or GPS accuracy.
- Map options: layers, brightness, contrast, saturation, your own tile server.
- Russian language, switched without a restart.
- "About" window.
- Archive for Windows that runs without installation.

## 0.1.0

### Added

- Replay of MAVLink telemetry logs (`.tlog`) on a map, with seeking and playback up to 20x.
- Readings, charts and link quality at the selected moment.
- Autopilot messages that follow the time cursor.
- Flight events in plain words: low battery, GPS loss, link loss, autopilot errors, mode changes,
  height above a limit.
- PDF report with a summary, the track, the height chart and events.
