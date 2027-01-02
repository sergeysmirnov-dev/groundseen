# GroundSeen

A desktop ground control station for civil drones. It is designed to plan and fly missions, and then show
what the drone filmed, in how much detail, and what it missed.
Intended for civil surveys, site inspection and search for missing people.

**Status: early development.** The application receives MAVLink telemetry from a drone or opens a recorded log
(`.tlog`), lists what went wrong, shows which parts of a site were filmed and saves a PDF report.
It plays the video of a flight next to the map, plans the next flight and compares it with the one that was flown.

![A lost GPS signal, a replay, the outline of a site, its gaps and the moments when a place was filmed](docs/images/demo.gif)

![The video of a flight next to the map with the filmed part of a site, its gaps and the area of the video](docs/images/video.png)

| Coverage check | PDF report |
|---|---|
| ![The filmed part of the site is green, the gaps are orange](docs/images/review.png) | ![Coverage of the site, events and markers on a page of the report](docs/images/report.png) |

## What works now

- **Coverage check.** Outline a site and see what was filmed with the detail you need, what was filmed with less
  and what was never in the frame, with a list of gaps. Works from telemetry, no video needed. For a drone that takes
  photos, the photos are counted. With a video you choose what counts: the whole flight, only what was recorded,
  or only what somebody has watched. So a place that was filmed but never looked at is still shown as open.
- **When was this place filmed?** Click the map to get every moment when the place was in the frame, the finest
  detail first. Another click moves the replay there.
- **Geo-referenced video.** Add one or several videos of a flight: they follow the same time cursor as the map and the
  charts, and the map shows the area that they cover. Click
  the picture to find the place on the map, or select a place and see where it is in the picture. A video with telemetry
  inside, or with the `.srt` file of a DJI drone next to it, needs no log at all.
- **Pictures for a map.** Save the picture on the screen or a series over the site as JPEG files with coordinates, height and
  time in the tags that photogrammetry programs read.
- **Hints for a search.** The program looks through the videos in the background and marks places where there may be a
  person: on the map, on the time line, in the picture and in a list with cut-outs. You decide about each one: a person, a
  clue or nothing. Everything runs on your computer, see [what the hints can do](#what-the-hints-can-do).
- **Several flights over one site** are counted together. Fly a short route over the gaps, add the first log and see
  whether they are closed.
- **Live flight** over UDP on the same screen. The filmed area grows during the flight, so a gap can be closed before
  landing. You can look back without losing the live data. Every flight is recorded as a `.tlog`.
- **Live video** of the camera over RTSP, next to the map. It is recorded as it comes, without encoding it again, and you can
  look back at any moment while the camera goes on. The search for people can follow the camera, some seconds behind.
  Tried with an RTSP server on one computer, not with a real camera yet.
- **Warnings** of a live flight stay on the screen until you close them.
- **Simple commands** for copters with ArduPilot: take off, fly to a place, stop, return, turn and zoom the camera. They are off
  by default and show the answer of the autopilot. Tried with the simulator of ArduPilot, not with a real aircraft.
- **Manual control** with the keyboard (W, A, S, D, Q, E, C, Z) or two sticks on the screen, for a mouse or a touch
  screen. The drone stops when you let go.
- **Route and fence.** Draw them on the map, send them to the copter and start the flight. A site needs no drawing point
  by point: the program covers it with strips for your camera and tells the detail you will get. If a flight left gaps,
  another button makes a short route only over them.
- **Plan against flight.** Which points were reached, how far the drone was from its route, when it left the fence.
  A route that was sent during a recording can be taken from it.
- **Terrain.** The heights of the ground are loaded by the program. The coverage check follows hills and valleys, a route
  is checked for places that are too close to the ground, and the height limit is counted from the ground below.
- **Lines, areas and files.** Measure a distance, mark a road and make a route along it, exchange everything drawn on the
  map as GeoJSON or KML.
- **Replay:** exact seeking, playback up to 20x, damaged logs are read as far as possible.
- **Events in plain words:** low battery, GPS loss, link loss, autopilot errors, mode changes, height above a limit.
  Each one says what was measured, for example "Position jumped 18 m when it returned".
- **Readings and charts** at the selected moment, with link quality calculated from lost packets.
- **Autopilot messages** that follow the time cursor.
- **Markers** with a name and a note, tied to a moment of the flight.
- **Map:** track colored by altitude, speed or GPS accuracy, layers, a dimmed background, your own tile server
  or a folder with tiles for work without internet.
- **PDF report** with a summary, the track, the height chart, the coverage of the site, events and markers.
- **English and Russian**, switched in the menu without a restart.

> Demo project, civil use only. Not tested with a real aircraft.
> If you connect one, you do so at your own risk: the author is not liable for crashes, damage or injury.

### What the coverage numbers mean

- The detail is the size of one video pixel on the ground, calculated for every part of the frame separately.
- The usual error of the ground height is several metres, in mountains more. Without the heights the ground is
  considered flat, as high as the takeoff point, and on slopes the error can be large. The map says which one is used.
- If the log says when photos were taken, only the photos count. Otherwise the camera is considered on during the whole
  flight.
- Trees, shadows and motion blur are not known from telemetry, so "filmed" does not mean that everything there can be
  seen.
- Camera angles come from the log. If it has none, you have to confirm how the camera was pointed.
- A zoomed camera has to report its new angle of view, otherwise the filmed area is calculated with the old one.
  The map and the report warn when the log shows a zoom without a new angle.
- The `.srt` files of DJI drones differ from model to model. The route and height are read from files like those of the
  Mavic 3. Files of the Air 2, Air 2S and Mavic 2 give only the route, and older kinds are not read. The flight logs of
  the DJI apps (`.txt`) are encrypted and cannot be opened.

### What the hints can do

The search for people is experimental: it was measured on open pictures, but not yet on a whole search flight.

- They only draw attention. No hint does not mean that nobody is there: people who lie in high grass, sit or stand in deep
  shade are often missed.
- Only people are looked for. Nobody is recognized or identified.
- Measured with `tools/measure_hints.cpp` on two open sets of pictures from drones, at the usual setting of 30%.
  A person counts as found when the middle of a hint is within 15 pixels of the person:

  | Pictures | Search | People found | Wrong hints in a picture |
  |---|---|---|---|
  | [SARD](https://zenodo.org/records/24034563), 61 frames of a drone video, 1920 x 1080 | usual | 77% | 0.07 |
  | the same | thorough | 86% | 0.10 |
  | HERIDAL, 34 photos of wild terrain, up to 4000 x 3000 | usual | 84% | 1.3 |
  | the same | thorough | 90% | 1.7 |

- A person has to be at least about 20 pixels long in the picture. The program tells how much of the video is too coarse.
- It looks at a place that goes through the picture at least three times, and more often than once a second only when the
  picture moves fast. With four processor threads a Full HD picture needs less than a second. A thorough search looks at the
  same pictures in full size too: it finds smaller people and takes about five times as long.
- A video without telemetry can be searched as well. The hints have no place on the map then, and after a sharp turn of the
  camera one person can get two hints.
- The model is made for ordinary cameras, not for thermal ones.

## Download

There is no installer. Download the archive for Windows 10 or 11 (64-bit) from
[Releases](https://github.com/sergeysmirnov-dev/groundseen/releases), unpack it and start `bin\groundseen.exe`.
The program is not signed, so Windows may show a warning at the first start.
Live flights, video, hints, commands, routes and terrain are newer than version 0.2.0 and need a build from source.

Open `survey_flight.tlog` from the same folder to try it. The changes of each version are listed in
[CHANGELOG.md](CHANGELOG.md).

## Connect to a drone

Press *Connect…* and set your radio software, companion computer or simulator to send MAVLink over UDP to the address
and port in the window, 14550 by default. The program only listens until you turn on the commands.
After that it sends a heartbeat once a second, and the drone may react to a lost connection as its own settings say.

**Video of the camera.** Enter its address in the same window, for example `rtsp://192.168.0.10:554/stream`, or later with
*Camera…*. The video and the `.tlog` are saved to the folder `GroundSeen` in your documents. The recording stops
when less than 2 GB are left on the disk, and a warning comes half an hour before. An hour of video usually takes 2 to 4 GB.
The program never deletes old recordings.

To try it without a drone, install [pymavlink](https://pypi.org/project/pymavlink/) and run one of these:

```
python tools/drone_sim.py                          # a small copter that obeys the commands
python tools/flight_sim.py --udp 127.0.0.1:14550   # the test flight in real time, --photos 5 adds photos
```

**Maps without internet.** In *Map…*, *Map server…* choose a folder with tiles named `zoom/x/y.png` or `.jpg`.
QGIS makes such a folder with the tool "Generate XYZ tiles (Directory)". It also works for your own aerial photos.
Please do not download large areas from the OpenStreetMap server: its rules forbid that.

**Terrain.** The heights for the area of a flight are loaded once from [Terrain
Tiles](https://registry.opendata.aws/terrain-tiles/), about 0.1 MB for 7 x 7 km, and kept. On flat land they
change little. In a test over hills about 50 m high, flights at 60 m that seemed to film everything really filmed 90% on
average, and an object seen at 45° was placed 11 m away from its real position. For work without internet choose a folder with files in the
format of the SRTM mission in *Map…*, *Ground heights…*: one for each degree, for example `N44E020.hgt`. The loading can
be switched off there too.

## Goals

- **Flight and review on one screen.** Routes, basic commands and live data share the layout with recorded flights.
- **Events in plain words.** Lost GPS, low battery or a broken link is listed with its measured effect.
  Selecting an event moves the map and instruments to that moment.
- **Honest estimates.** The limits of a calculation are shown next to its result.
- **Local data.** Flight logs, sites and markers stay on the user's computer. Only map tiles and ground
  heights are requested from a server, and it sees the area of the flight. Both can come from a folder instead.

The design and the reasons behind it are described in [docs/architecture.md](docs/architecture.md).

## Roadmap

| Version | Content |
|---|---|
| 0.1 | Log replay, instruments, flight events, basic PDF report |
| 0.2 | Coverage check from telemetry: filmed area, ground resolution, gaps; when a selected place was filmed |
| 0.3 | Geo-referenced video on the shared timeline, export of frames with coordinates |
| 0.4 | Live telemetry and video, gimbal, basic flight commands, offline maps |
| 0.5 | Route, planned versus actual flight, terrain elevation |
| 0.6 | Hints for finding missing people in video |
| 0.7 | Virtual joystick |

Flight commands are developed and tested with a simulator.

## Build

Requirements: a C++20 compiler, CMake 3.25+, Ninja, Qt 6.12 with the Qt Location,
Qt Multimedia and Qt Positioning modules and the Qt Linguist tools. The FFmpeg libraries come with Qt Multimedia.

On Windows, run these commands in the "x64 Native Tools Command Prompt for VS 2022",
with `CMAKE_PREFIX_PATH` pointing to the Qt kit, for example `D:\Qt\6.12.1\msvc2022_64`:

```
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

**Search for people** is optional. Unpack [ONNX Runtime](https://github.com/microsoft/onnxruntime/releases) 1.32 or newer
and give `-Donnxruntime_DIR=<folder>/lib/cmake/onnxruntime`. The model is the file `onnx/model_fp16.onnx` of
[rfdetr_nano-ONNX](https://huggingface.co/onnx-community/rfdetr_nano-ONNX), 54 MB. Choose it in the program, or give
`-DGROUNDSEEN_PEOPLE_MODEL=<file>` and it is put next to the program.

Open `tests/data/survey_flight.tlog` to try it. The file can also be given on the command line.
This simulated flight is generated by `tools/flight_sim.py`. The camera is raised for half a minute on purpose:
outline the area of the flight on the *Coverage* tab to find the gap.

On Windows, `cmake --build --preset windows-release --target package` makes an archive that runs on another computer
without Qt: `build/windows-release/GroundSeen-<version>-windows-x64.zip`. The licenses of the libraries are inside.

`linux-debug` presets are provided but have not been tested yet.

## License

Copyright (C) 2026 Sergey Smirnov

GroundSeen is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of the
License, or (at your option) any later version. It comes with no warranty. See [LICENSE](LICENSE).

The application uses [Qt](https://www.qt.io) under the LGPLv3, linked dynamically.
Video is decoded by [FFmpeg](https://ffmpeg.org) under the [LGPL 2.1](third_party/ffmpeg/COPYING.LGPLv2.1) or later, linked
dynamically; its libraries come with Qt.
People in a video are searched with [ONNX Runtime](https://onnxruntime.ai) under the MIT license and the model
[RF-DETR](https://github.com/roboflow/rf-detr) Nano by Roboflow under the [Apache License 2.0](packaging/Apache-2.0.txt).
It includes generated [MAVLink](https://mavlink.io) headers under the [MIT license](third_party/mavlink/LICENSE).
The icons are from [Lucide](https://lucide.dev) under the [ISC license](third_party/lucide/LICENSE).
Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).
