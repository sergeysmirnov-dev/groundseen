# Architecture

This document describes the design of the application. Commands and live video were tried only with simulators so far.

## Goals

1. The same screen works for a recorded flight (*Review*) and a live one (*Flight*).
2. Moving to any moment of a flight is instant and exact.
3. The same log always produces the same events.
4. Damaged or incomplete data never crashes the application.

## Overview

```mermaid
flowchart LR
    tlog[Log file] --> parser
    video[Video file] --> klv[Telemetry inside the video]
    klv --> store
    video --> player[Video player]
    camera[Camera stream] --> recorder[Receiver and recorder]
    recorder --> video
    recorder --> player
    cursor --> player
    player --> qml
    udp[UDP link] --> parser
    parser[MAVLink decoder] --> store[(Flight store)]
    store --> rules[Analysis rules]
    rules --> events[(Events)]
    store --> coverage[Coverage calculation]
    site[Site outlined by the user] --> coverage
    coverage --> models
    cursor[Time cursor] --> models
    store --> models[Qt models]
    events --> models
    models --> qml[QML]
    qml --> commands[Commands]
    commands --> udp
```

It is one application built from static libraries. Dependencies point one way, towards `core`:

| Library | Responsibility | Depends on |
|---|---|---|
| `src/core` | Time, vehicle samples, flight store, areas, routes, heights of the ground | C++ standard library only |
| `src/mavlink` | Decoding messages, converting units, packing commands and routes, waiting for the answers | `core`, generated MAVLink headers |
| `src/klv` | Telemetry that cameras write into a video (MISB ST 0601) | `core` |
| `src/sources` | Reading log files and the subtitles of DJI drones, UDP link with recording | `mavlink`, generated MAVLink headers, Qt Network |
| `src/analysis` | Rules that find events, comparison of a flight with its route, height of a route above the ground, steps for the track color | `core` |
| `src/coverage` | What the camera saw: footprint, detail, gaps, moments of a place; a route over a site or over its gaps | `core` |
| `src/hints` | Search for people in pictures: cutting a frame into tiles, asking a model through ONNX Runtime, joining findings of one person by the place on the ground | `core`, `coverage` |
| `src/map` | Map view with a background and data layers, pictures and outlines on the ground | Qt Location |
| `src/video` | The exact picture of a video file for any moment, data tracks as they are; receiving and recording a camera stream | Qt Multimedia, FFmpeg |
| `src/models` | Worker thread, Qt models for QML | `core`, `mavlink`, `sources`, `analysis`, `coverage`, `hints`, `klv`, `video`, Qt |
| `qml` | Application screens, no calculations | `models`, `map`, `video` |
| `src/app` | `main` | all of the above, Qt |

## Key decisions

### The whole flight is kept in memory

A source decodes messages and appends samples to the flight store. Each kind of data is an array
sorted by time, so the state at any moment is a binary search.

Replay therefore does not send old messages through the program again. It only moves the time cursor,
which makes seeking exact and lets any playback speed use the same code.

*Cost:* memory grows with flight length. A log of 3 hours 18 minutes takes about 140 MB together with the map.

### Review and Flight differ only in the source and the cursor

| Mode | Source | Time cursor |
|---|---|---|
| Review | Log file | Moved by the user or by playback |
| Flight | UDP link | Follows the newest sample |

Both sources fill the same store, so the map, charts, events and coverage work without knowing where the data came from.
The readings are updated ten times a second. Charts and events are made again from the whole store once a second: for
a flight of three hours the calculation takes about 7 ms. Between two refreshes everything that goes on now is drawn
up to the newest moment, and in the first minute the time line shows a whole minute, so nothing jumps. The user can
look back at any moment while new data keeps arriving, and return to the present.

When a live flight ends, it is exactly the flight that its recording will show. A test compares them.

### Silence is data too

A log ends with the last packet, so a drone lost in the air would look like a flight that simply ended. The station
writes its own heartbeat into the recording once a second: it proves that somebody was still listening. If the motors
were running at the last heartbeat of the drone, up to ten seconds of silence belong to the flight and are reported as
a lost link. After landing the drone is just switched off, and nothing is reported.

### Time comes from the data

All timestamps are Unix microseconds taken from the recording, never from the system clock.
A live packet gets its time once, on arrival, and the recording keeps the same number. The clock of the computer is read
only at the start of the connection, so setting it during a flight changes nothing.
Each source reports the time range it covers, and the timeline combines these ranges. The offset between the clocks of a
video and a flight is stored separately.

### Data belongs to a vehicle

Samples and events are stored per MAVLink system ID, even though the interface shows one vehicle.
Adding this later would affect every layer.

### Two extension points

Interfaces exist only where several implementations are certain:

- **Telemetry source:** log file or UDP.
- **Analysis rule:** one class per kind of event. A rule reads the stored flight and keeps no state, so the
  same rule works on a log and, run again every second, on a live link. Thresholds come from settings.

A new source or rule is a new class plus one line of registration. There is no runtime plugin system:
nobody needs to add modules without rebuilding, and it would complicate deployment and testing.

### Map and video are reusable modules

Both are useful outside a ground station, so they follow stricter rules:

- they know nothing about drones, MAVLink or this application;
- they accept simple data: coordinates, a list of points, a file, a position in time;
- each has its own `CMakeLists.txt` and tests.

A camera footprint, for example, is calculated elsewhere and reaches the map as a plain polygon.
The modules stay in this repository until a second project needs them. Splitting earlier would mean
maintaining versions with only one user.

### The map is two maps

The lower one draws the tiles, the upper one is transparent and holds the data. Only the lower one goes through
the brightness, contrast and saturation filter, so the colors of the data always match the legend.
Tiles come from a server or from a folder: Qt reads local files through the same address.

A long track is drawn in pieces. Qt cuts a line at the edge of the map very slowly when the line has many
thousands of points: a three hour flight took 430 ms per frame as one line and takes about 30 ms in pieces.

### One owner for shared data

Sources read and decode on a worker thread and pass finished batches to the main thread, which owns
the flight store. The interface stays responsive and the store needs no locks.

During a flight the main thread may be busy for a moment. Messages that come meanwhile wait together and are shown at
once. In a queue each of them would be shown one after another, and the screen would tell the past as if it were now.

### Notes are kept next to the settings, not in the log

The outlined site, the markers, the videos and the confirmed camera direction belong to one flight. They are saved in a small JSON
file named after a hash of the first 4 KB of the log. They are found again even if the log is renamed or moved, a live
flight has its name soon after the start, and the log itself is never changed. A damaged notes file is put aside and
not overwritten.

### Texts are made where they are shown

`core`, `analysis` and `coverage` return numbers and types, never sentences. Sentences appear in QML and in a few
functions of `models`, so there is one place to translate and the calculations do not depend on the language.

The language can be changed while a flight is open. QML texts follow by themselves; the texts made in C++ are
made again from the stored results, without another analysis. `Language` also sets the default locale, which
gives dates and the decimal mark.

## Video

**The player has no clock.** Whoever moves the time cursor plays the video: at any speed, backwards, or jumping from event
to event. The player only answers which picture was on the screen at a moment. So the video, the map and the charts cannot
drift apart, and a slow computer skips pictures instead of falling behind.

**Why FFmpeg and not the player of Qt.** `QMediaPlayer` runs on its own clock, seeks to an approximate place and does not
hand out the data track with the telemetry. The FFmpeg libraries come with Qt Multimedia, so there is nothing new to
install or to ship; only `VideoOutput` of Qt draws the picture.

**Exact pictures.** Going forward, pictures are decoded one after another. For a jump the decoder starts at the key frame
before the moment. MP4 files have a table of key frames. A transport stream (`.ts`) has none, so the file is read once from
the beginning to the end, and the same pass collects the telemetry.

**The start of the video in the flight** comes from the first of these that is known: set by hand; the clock of the
telemetry; the creation time in the file. The screen says which one it was, because the clock of a camera is
often wrong. Nothing guesses the offset from the pictures.

**Several videos.** A camera cuts a long flight into files. They are read one at a time in the background, and the time
cursor chooses which one is shown. What each of them covers is saved in the notes, so the coverage is right before the
files have been read again.

**A flight from a video.** Telemetry inside a video, or in the `.srt` file of a DJI drone next to it, becomes the same
vehicle samples as those of a log. Events, charts and coverage work without knowing the difference. Heights are
counted from the ground in the middle of the first picture, because a video does not tell where the drone took off.
An `.srt` file has no heading; the direction of flight stands for it, and the screen says so.

**Place and picture.** The ray through a point of the picture meets the ground at one place, and the other way round. This is
the same calculation as for the coverage, so a mark on the video and the cells on the map agree with each other. The
error is that of the telemetry: one degree of the camera angle is about 1 m on the ground from a height of 50 m.

**Saved pictures** get their place, height, direction and time as Exif, which programs for making maps can read. The
tags are written by a small class of our own: one table of numbers does not need another library.

**Live video is a file that grows.** The stream is written into a transport stream file as it comes, and a table of its key
frames is made at the same time. So looking back during a flight works like any other video, and the search for people reads
the same file. While the time cursor follows the flight, the player gets the pictures directly from the decoder: 40 ms from
the camera stand-in to the program on one computer.

- Receiving and decoding have a thread each. If decoding is too slow, pictures are left out up to the next key frame, but the
  recording loses nothing.
- The start of the recording is the smallest difference between the time a packet came and its own time: a packet can be late
  but never early. The delay of the camera itself is unknown, so the start can be corrected by hand.
- After a break the program connects again and begins another file. The old picture stays, dark and with a note, because an old
  picture that looks like a new one is dangerous.
- RTSP goes over TCP: UDP loses packets in a radio link, and firewalls often stop it.
- The address may contain a password, so it never appears in messages of the program.

Known limits:

- Decoding uses the processor, not the video card.
- Video that came before the first message of the drone can be watched only by opening the file.
- Telemetry in a video that is not MISB ST 0601 is left out.

## Coverage

The filmed area depends on the aircraft position, camera angles and field of view, so it does not need the
video itself. By default the camera counts as on for the whole flight, because a log rarely says when it was recording.
When videos are added, the map shows the area that they cover, and the user may let only their time count. The program does
not do that by itself: it cannot know whether all the videos were added.

**Watched.** A place that was filmed is still a gap in a search while nobody has looked at it. `WatchedVideo` remembers
which seconds of a video were played on the screen, not faster than 2x, and the user may let only them count. The seconds
are those of the video, so they stay right when its start is corrected. The program knows what was on the screen, not
where the operator was looking.

1. **Views.** Five times a second the camera position and direction are taken from the log. Between two samples the
   position is interpolated; if they are more than three seconds apart, there is no view.
2. **Grid.** The site is divided into square cells, at most 300 along a side. For each cell the finest detail
   among all views is kept.
3. **Result.** Each cell is filmed with the required detail, filmed with less, or was never in the frame. Connected
   cells without the required detail form a gap. Changing the required detail only repeats this step.

**Detail** is the distance on the ground between the rays of neighbouring pixels, the larger one of the two
directions. It is calculated for every cell and every view, because in a tilted view the far edge is much coarser
than the near one. Rays that go less than 10° below the horizon are ignored: a small angle error would move them
by hundreds of metres.

A place is described by three separate numbers: detail, angle from the vertical and the number of directions it was
filmed from. Morse, Engh and Goodrich combine such values into one
[measure of see-ability](https://students.cs.byu.edu/~mike/mikeg/papers/MorseEnghGoodrichHRI2010.pdf).
We do not: a number from 0 to 1 is hard to explain to an operator, and a place filmed from one side
only would get a low score even when it is clearly visible.

**Photos.** ArduPilot reports the place and the height of every photo it took (`CAMERA_FEEDBACK`). If a log has such
reports, only the photos count: the time between them would hide real gaps. The user may switch to the whole flight when
the drone also recorded a video. The report has the angles of the drone and not of the gimbal, so the camera angles come
from the telemetry of the same moment. Every photo is a moment of its own, and a place shows on how many of them it is.

**Several flights.** A gap is usually closed by another flight, so other logs over the same site can be counted together
with the open one. Their positions are put into its local frame, and the cells do not care which flight filmed them. The
heights of a flight begin at its own takeoff point, so the difference between the takeoff points is added when the
ground is known. Every flight keeps what the user said about its camera. If nothing is known, the camera is considered
the same as in the open flight. A flight that cannot be counted stays in the list with the reason. Only the paths are
saved, with the notes of the open flight.

Known limits:

- The size of a pixel is calculated for level ground, also on a slope.
- Without reported photos the whole time in the air counts as filmed, because a log rarely says when the camera was
  recording.
- `MOUNT_STATUS` messages are not used: the protocol does not say whether their angles are relative to the
  aircraft or to the horizon. If the log has no other angles, the user confirms how the camera was pointed.
- ArduPilot reports a gimbal on plain servos with the angles of the servos, which count from the body of the drone, and marks
  them as angles from the horizon. The data itself tells the difference: when the drone leans, a level camera keeps its
  angle and a servo moves by the same amount the other way. After five such moments the lean is added back.
- Lens distortion is not taken into account.

The calculation runs on a worker thread. If the settings change meanwhile, the old result is thrown away.

### Ground heights

Without heights the ground is flat, as high as the takeoff point. With them a grid of heights with a step of
30 m is prepared once for the area of the flight and 2 km around it, in a worker thread. The calculation reads only this
grid and does not know where the heights come from: a folder with `.hgt` files or squares of a web map in which the color
of a point is its height. The reader names the squares that are missing, they are loaded, and it reads again. Until then,
and without internet, the ground is flat and the map says so.

- The height is always the difference to the ground at the takeoff point, both taken from the same source. So it does not
  matter how high the drone thinks it is above the sea, and a constant error of the source disappears.
- For every place the straight line to the camera is followed. If a hill rises above it, the place was not seen. The
  line may touch the ground by up to 5 m, because the heights are not more exact than that.
- The color of a point of a square belongs to its north-western corner, not to its middle. This was found by
  moving a square against two other sources of heights. Half a point is 14 m on the ground.
- If the file for the flight is missing, the ground stays flat and the map names the file. A missing file next to the
  flight only means that the height at the border goes on.

The same heights are used for the height limit, which is counted from the ground in Europe. An excess of up to 5 m counts
only if the height above the takeoff point is over the limit too, otherwise errors of the heights would give warnings.

## Route

The plan belongs to no recording: a route, a fence and lines are saved in one file and are still there the next time.

**Exchange with the autopilot.** The receiver of a list asks for its items one by one, so a lost packet is just asked
for again. `PlanTransfer` is a state machine without a network and without a clock: it gets messages and the time and
says what to send, which makes lost packets and silence easy to test. ArduPilot keeps the home position in the first
item, and a takeoff is added before the first point. A route can be started from the program only when the drone has
exactly the one on the screen.

**Comparison with a flight.** A point is reached when the drone passed within 5 m of it. The line between two positions
counts too, because a fast drone reports a position only every few metres. The first visit counts, not a closer one on
the way home. The farthest place is searched between the first and the last point reached: the way to the route and back
is no deviation. Time without a link is not judged.

**A route in a recording.** A log contains what the station sent and received. The route counts when all its items are
there and the receiver has confirmed the list.

**Height above the ground.** An autopilot flies straight between two points, so the line is checked every 15 m and not
only at its ends. For a live drone the takeoff point is known. Without one it is assumed at the first point, and the
panel says so. Closer than 15 m to the ground gives a warning.

**A route over a site.** Strips go along the longest side of the area, because turns take time. Their distance follows
from the height, the view angle and the overlap. A test flies such a route and lets the coverage check confirm that no
gap is left.

**A route over the gaps.** Every gap gets strips of its own, along the direction in which it is the narrowest, so a
thin gap between two lines needs only one. A strip has a break where there is nothing to film. Then the nearest strip is
always flown next. This is not the shortest route possible, but it is close, takes no time and is easy to follow on the
map. A test flies it and checks that the gaps are closed.

**Files.** A shape from a GeoJSON or KML file never replaces a route, a fence or a site that is already there: it
becomes a line. The user decides what to do with it.

## Events

An event has a start and end time, vehicle, position, type, severity, measured value and threshold.
The user-facing sentence is built from these fields in the application layer, so rules stay
independent of language.

An event states only what the data supports, and a cause is only ever given as possible. While GPS is lost, the true
position is unknown, so the text says "position jumped 18 m when GPS returned", not "the drone drifted 18 m".
A mode change quotes the last warning the autopilot sent before it, without saying that one caused the other.

A value that trembles around a limit gives one event, not many: short breaks do not split it.

In a live flight every new warning also appears in a strip under the map and stays there until the operator closes it,
even when the problem is over. Its text follows the event, for example how long GPS was lost.

## Commands

The program only listens until the user turns the commands on for this connection and accepts the warning. Before that
no packet leaves the computer, and a test checks it.

A command is one or several steps. The next step is sent only after the autopilot has accepted the previous one: for a
takeoff these are the Guided mode, starting the motors and the takeoff itself. Without an answer a step is repeated
twice with the number of the attempt, and then the user sees that the drone did not answer. The safety checks of the
autopilot are never skipped. A new command replaces one that is still waiting. The camera has its own line of commands,
so turning it does not interrupt a takeoff.

What the buttons allow depends on the newest data, not on the moment under the time cursor.

- "Stop" switches to Brake and not to Loiter: Brake needs no pilot, while Loiter follows the sticks of a remote control.
- "Fly here" sends the coordinates as whole numbers (`COMMAND_INT`). The other form of the command would round them to a
  metre or two.
- If the drone does not send its position, attitude, battery, GPS or camera angles, the program asks for them. An autopilot
  that has started again forgets this, so it is asked again when the position stops coming. Until the position is there,
  a takeoff is not offered: with an old height the drone could be in the air.
- When a takeoff is refused, the reason comes as a separate text message. It is shown with the answer, next to the buttons.
- The camera zooms while a button is held, because not every camera can go to a given zoom. ArduPilot often reports the angle
  of view from its settings, and that number stays the same after zooming. The filmed area would then be too large without
  anybody noticing, so the map and the report warn when the reported angle does not follow the zoom. The program asks for the
  zoom percentage (`CAMERA_SETTINGS`) and keeps the answers to zoom commands, so the warning is there for a recording too.

### Manual control

The sticks on the screen send speeds and not positions of sticks of a remote control (`SET_POSITION_TARGET_LOCAL_NED`
instead of `MANUAL_CONTROL`). Speeds are in metres per second, so the limit chosen by the user means the same for every
copter, and a real remote control keeps its channels.

The drone has to stop when anything goes wrong:

- The speeds are repeated ten times a second. ArduPilot stops by itself when they stop coming, by default after three
  seconds. They are sent from the thread of the screen on purpose: if the screen freezes, the drone hears nothing more.
- A stick ends its work when it is released, when the window loses the focus and when the panel closes. Then the
  program sends zero speeds several times, because one packet may be lost.
- The keys let go also when a field or a dialog takes the keyboard: the release of a key would not be heard any more.
  The letter on the key counts, and with another alphabet the key in the same place.
- The sticks work only in the Guided mode. If the drone is in another mode, the user takes it over with a separate
  button. When the pilot changes the mode with the remote control, the sticks let go and have to be pressed again.
- Any other command ends the steering without a zero speed, which would cancel the new command.
- The sticks do not lower the drone below 3 m above the takeoff point and do not raise it above the height limit.

Only copters with ArduPilot are supported: the numbers of the modes differ between vehicles. Commands are not signed
(MAVLink 2 signing), so anyone in the same network could send them too.

## Hints for a search

The program marks places in a video where there may be a person. It never says that nobody is there.

- **The movement of the camera decides how often to look.** From the telemetry the program knows how far the ground moves in
  the picture, and it looks again before that is a third of the picture: a place that goes through is seen at least three
  times. A picture that stands still is searched once a second, a fast one up to five times. Without the camera angle the pace
  is constant.
- **Tiles.** From the air a person is some tens of pixels long, and the model takes only 384 x 384 pixels. So the picture is
  made half as large and cut into squares that overlap by more than a person. The model likes to put a thin strip along the
  edge of a square; such strips are dropped. A person cut by the edge is not a thin strip and stays.
- **During a flight** the search takes the newest picture right from the camera, because the file has it only a second later. The
  pictures in between wait for a quiet moment or for the time after the flight.
- **Frames in the picture** follow the picture itself: the program measures how it moves and shifts them by as much. Telemetry
  is late or early by a part of a second, and in a turn a frame that follows it is next to the person. It helps only where
  there is nothing to compare, above water or snow. When the picture clearly shows another place, there is no frame.
- **Frames on a live picture** are always a little late. Only the findings of the last searched picture are shown: people walk, and an old
  frame would be next to them. Without data from a drone the flight is as long as its video, so the search works for a
  camera alone too.
- **Two sizes in the thorough search.** The full size finds small people and loses some large ones, which no longer look like
  a person in one square. So the thorough search looks at the same pictures in both sizes and joins what it finds. It takes
  about five times as long.
- **A place, not a picture.** Findings are put on the ground with the camera angle, and those that a walking person can
  connect become one hint. Two findings in one picture are always two hints.
- **A crowd is one group.** Hints within 25 m of the first one are one line in the list, up to
  40 of them. A verdict can be given for the whole group, and its pictures are on the screen then. The list has room for
  the 300 surest groups, so a crowd cannot push out somebody who is alone.
- **What is on the screen stays there.** Pictures are not searched in the order of time: during a flight the newest one comes
  first, and those that were left out are searched later. `HintBook` takes one picture after another, in any order, and only
  adds: a finding never moves to another hint, a hint never moves to another group, and new groups come at the end of the
  list. So the work for a picture does not grow with the flight either. Everything is put together again only when another
  flight is opened or the user changes the camera, the start of the video or the limit.
- **Signs on the map** that would lie on each other become one with a number. This depends on the zoom only: moving the map
  changes nothing. The first hint gives the place of the sign, otherwise it would move with everything that is found.
- **Without telemetry** there is no ground to put a finding on. The program compares small grey copies of the searched pictures
  and learns how far the picture moved between them, so a person gets one hint while the camera follows. Turning and
  zooming are not measured: after a sharp turn the same person can get a second hint. Such hints have no coordinates.
- **The operator decides.** A person or a clue becomes a marker with its own sign, so it gets into the report and the
  exported files.
  The model has classes for bags too, but it did not find real rucksacks from above, so clues are marked only by hand.
- **Results are kept** next to the notes of the flight, with small cut-outs. Weak findings are kept as well: moving the limit
  needs no new search.
- **Too coarse.** From the height and the camera the program knows how long a person would be in the picture, and says how much
  of the video cannot give hints.
- **ONNX Runtime** runs the model on the processor. Only `person_finder.cpp` knows it, and the program can be built without
  it. The library can report to its authors how it is used; this is switched off before the first use.
- **Tests** use a tiny model that finds red squares, so they know exactly what has to be found.

## Link quality

The autopilot numbers its packets, so missing numbers show how many were lost. The quality is the share
of packets received during the last five seconds. After three seconds without any packet the link counts
as lost: charts break there instead of drawing a line through the gap, and the readings keep the last
known values next to a "Lost" mark.

## Errors

Damaged packets are skipped and counted, then reading continues with the next valid packet.
The packet checksum does not cover the time in a log file, so a single timestamp that contradicts its
neighbours is replaced with the previous one and counted.
The interface shows how much was skipped. A gap in the data is itself an event.

## Testing

- The screen is tested with Qt Quick Test: it opens a real log, clicks and presses keys.
- `core`, `mavlink`, `analysis`, `coverage` and `hints` are tested without a window.
- Test logs are generated by a script in `tools/`, so every planted problem is known in advance.
- Each rule has at least two tests: the event is found, and no event is reported on normal data.
- Log reading is tested with truncated and corrupted files.
- The same flight is given to the program in small parts, as if it were live, and has to give the same result as the
  log.
- Commands and routes are tested with a fake drone that accepts, refuses, loses packets or stays silent.
  `tools/drone_sim.py` flies by the commands and is meant for trying the program by hand. Neither of them replaces a
  test with the real autopilot software.
- The generated flight has a planted gap: the camera is raised for half a minute. The test checks its place and size.

A note for debug builds with Qt 6.12.1: reading a property of a QML object that belongs to another QML file through
an alias may stop the program at start with an assertion inside Qt. That is why the outline editor is hidden inside
`FlightMap.qml` and controlled with functions.
