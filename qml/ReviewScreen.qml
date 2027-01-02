// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtPositioning
import GroundSeen.Models
import GroundSeen.Video

FocusScope {
    id: root

    required property FlightReplay flight
    required property CoverageCheck coverage
    required property FlightPlan plan
    required property LiveLink link
    required property MapOptions mapOptions
    required property Language language
    // Kept in the settings.
    property alias peopleModel: hintSearch.modelPath
    property alias leastHintPercent: hintSearch.leastPercent
    property alias cameraAddress: liveVideo.address

    // The map moves with a live drone until the user moves it by hand.
    property bool mapFollows: true

    focus: true

    // Gives the keyboard back to the playback after the user typed into a field.
    function takeFocus() {
        focusHolder.forceActiveFocus()
    }

    Item {
        id: focusHolder

        focus: true
    }

    // Buttons take focus only with Tab, so after a click these keys still control playback.
    Keys.onSpacePressed: event => {
        if (!steeringPanel.visible)
            flight.togglePlaying()
        else if (!event.isAutoRepeat)
            droneCommands.stop()
    }
    Keys.onLeftPressed: flight.seek(flight.positionS - 5)
    Keys.onRightPressed: flight.seek(flight.positionS + 5)

    Keys.onReleased: event => { event.accepted = steeringPanel.takeKey(event, false) }
    // While the site is being outlined, these keys edit the outline.
    Keys.onPressed: event => {
        event.accepted = steeringPanel.takeKey(event, true)
        if (event.accepted || !map.outlining)
            return
        event.accepted = true
        switch (event.key) {
        case Qt.Key_Escape:
            map.cancelOutline()
            break
        case Qt.Key_Return:
        case Qt.Key_Enter:
            map.finishOutline()
            break
        case Qt.Key_Backspace:
            map.removeOutlineCorner()
            break
        default:
            event.accepted = false
        }
    }

    function showMoment(timeS: real, coordinate) {
        seekOnly(timeS)
        if (coordinate.isValid)
            map.showCoordinate(coordinate)
    }

    // For a click on the map: what was clicked must stay under the mouse.
    function seekOnly(timeS: real) {
        mapFollows = false
        flight.seek(timeS)
    }

    function showPlan() {
        map.showPath(plan.routePath.concat(plan.wayThere, plan.wayBack, plan.fence, ...plan.lines.map(line => line.path)))
    }

    function showEvent(index: int) {
        const event = flight.events[index]
        showMoment(event.timeS, event.coordinate)
    }

    function showMarker(index: int) {
        const marker = coverage.notes.markers[index]
        showMoment(marker.timeS, marker.coordinate)
        coverage.selectPlace(marker.coordinate)
    }

    function showHint(number: int) {
        hintSearch.chooseHint(number)
        const hint = hintSearch.hint(number)
        videoPanel.open = true
        showMoment(hint.timeS, hint.coordinate)
        if (!hint.coordinate.isValid)
            return
        coverage.selectPlace(hint.coordinate)
        if (coverage.placeInPicture)
            videoPanel.lookAt(coverage.picturePlace)
    }

    function addMarkerHere() {
        const place = coverage.place
        // A place that this flight never filmed gets the moment on the screen.
        const moment = place.moments.find(moment => moment.flightName === "")
        markerDialog.add(place.coordinate, moment ? moment.bestS : flight.positionS)
    }

    function draw(what: int) {
        map.startOutline(what)
        takeFocus()
    }

    FrameAnimation {
        running: root.flight.playing
        onTriggered: root.flight.advance(frameTime)
    }

    readonly property string videoFiles: "*.ts *.m2ts *.mts *.mpg *.mpeg *.mp4 *.mov *.mkv *.avi"

    VideoPlayer {
        id: videoPlayer
    }

    LiveVideo {
        id: liveVideo

        folder: root.link.logFolder
    }
    RecordingSpace {
        id: recordingSpace

        folder: root.link.logFolder
        video: flightVideo
        watching: root.link.active || liveVideo.active
    }
    Connections {
        target: root.link

        function onActiveChanged() {
            if (root.link.active && liveVideo.address !== "")
                liveVideo.start()
            else
                liveVideo.stop()
        }
    }

    FlightVideo {
        id: flightVideo

        readonly property bool any: names.length > 0 || liveVideo.active

        notes: root.coverage.notes
        player: videoPlayer
        camera: liveVideo
        onAnyChanged: videoPanel.open = any
    }

    Binding {
        target: root.coverage
        property: "videoSize"
        value: flightVideo.pictureSize
    }
    Binding {
        target: root.coverage
        property: "videoSpans"
        value: flightVideo.spans
    }

    WatchedVideo {
        id: watchedVideo

        video: flightVideo
        onScreen: videoPanel.visible && root.Window.visibility !== Window.Minimized
    }
    Binding {
        target: root.coverage
        property: "watchedSpans"
        value: watchedVideo.spans
    }

    HintSearch {
        id: hintSearch

        video: flightVideo
        coverage: root.coverage
    }

    FileDialog {
        id: modelDialog

        title: qsTr("Choose the model that finds people")
        nameFilters: [qsTr("Models (*.onnx)"), qsTr("All files (*)")]
        onAccepted: hintSearch.modelPath = hintSearch.pathOf(selectedFile)
    }

    PictureExport {
        id: pictureExport

        video: flightVideo
        coverage: root.coverage
    }

    PicturesDialog {
        id: picturesDialog

        anchors.centerIn: parent
        pictures: pictureExport
        coverage: root.coverage
        onClosed: root.takeFocus()
    }

    FileDialog {
        id: pictureDialog

        title: qsTr("Save the picture")
        fileMode: FileDialog.SaveFile
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        defaultSuffix: "jpg"
        nameFilters: [qsTr("Pictures (*.jpg)")]
        onAccepted: {
            const problem = pictureExport.saveShown(selectedFile)
            if (problem !== "")
                root.flight.showError(qsTr("Cannot save the picture: %1").arg(problem))
        }
    }

    FileDialog {
        id: videoDialog

        title: qsTr("Choose the videos of this flight")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Videos (%1)").arg(root.videoFiles), qsTr("All files (*)")]
        onAccepted: {
            for (const file of selectedFiles)
                flightVideo.open(file)
        }
    }

    FileDialog {
        id: openDialog

        title: qsTr("Open a flight log or a video")
        nameFilters: [qsTr("Flights (%1)").arg("*.tlog " + root.videoFiles), qsTr("All files (*)")]
        onAccepted: root.flight.open(selectedFile)
    }

    FileDialog {
        id: addFlightDialog

        title: qsTr("Add flights over the same area")
        fileMode: FileDialog.OpenFiles
        nameFilters: openDialog.nameFilters
        onAccepted: root.coverage.addFlights(selectedFiles)
    }

    FileDialog {
        id: reportDialog

        title: qsTr("Save report")
        fileMode: FileDialog.SaveFile
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        defaultSuffix: "pdf"
        nameFilters: [qsTr("PDF documents (*.pdf)")]
        onAccepted: {
            const problem = report.save(selectedFile)
            if (problem === "")
                Qt.openUrlExternally(selectedFile)
            else
                root.flight.showError(qsTr("Cannot save the report: %1").arg(problem))
        }
    }

    ReportWriter {
        id: report

        coverage: root.coverage
    }

    PlanFiles {
        id: planFiles

        plan: root.plan
        notes: root.coverage.notes
        onOpened: path => {
            root.mapFollows = false
            map.showPath(path)
        }
    }

    FileDialog {
        id: openPlanDialog

        title: qsTr("Open shapes for the map")
        nameFilters: [qsTr("Shapes (*.geojson *.json *.kml)"), qsTr("All files (*)")]
        onAccepted: sidePanel.fileText = planFiles.open(selectedFile)
    }

    FileDialog {
        id: savePlanDialog

        title: qsTr("Save the plan, the survey area and the markers")
        fileMode: FileDialog.SaveFile
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        defaultSuffix: selectedNameFilter.extensions[0] ?? "geojson"
        nameFilters: ["GeoJSON (*.geojson)", "KML (*.kml)"]
        onAccepted: sidePanel.fileText = planFiles.save(selectedFile)
    }

    MarkerDialog {
        id: markerDialog

        anchors.centerIn: parent
        notes: root.coverage.notes
        onClosed: root.takeFocus()
    }

    MapServerDialog {
        id: serverDialog

        anchors.centerIn: parent
        options: root.mapOptions
        onClosed: root.takeFocus()
    }

    ElevationDialog {
        id: elevationDialog

        anchors.centerIn: parent
        options: root.mapOptions
        onClosed: root.takeFocus()
    }

    TrackColors {
        id: trackColors

        flight: root.flight
        colorBy: root.mapOptions.trackColorBy
    }

    FlightAlerts {
        id: flightAlerts

        flight: root.flight
        // The operator may be looking at another window.
        onRaised: root.Window.window?.alert(0)
    }

    LimitsDialog {
        id: limitsDialog

        anchors.centerIn: parent
        flight: root.flight
        onClosed: root.takeFocus()
    }

    AboutDialog {
        id: aboutDialog

        anchors.centerIn: parent
        onClosed: root.takeFocus()
    }

    DroneCommands {
        id: droneCommands

        link: root.link
    }

    PlanExchange {
        id: planExchange

        commands: droneCommands
        plan: root.plan
    }

    PlanComparison {
        id: planComparison

        flight: root.flight
        plan: root.plan
        active: sidePanel.planOpen
    }

    RouteHeights {
        id: routeHeights

        flight: root.flight
        plan: root.plan
        elevationFolder: root.mapOptions.elevationSource
    }

    PlanDialog {
        id: planDialog

        anchors.centerIn: parent
        plan: root.plan
        commands: droneCommands
        exchange: planExchange
        heights: routeHeights
        onClosed: root.takeFocus()
    }

    SiteRouteDialog {
        id: siteRouteDialog

        anchors.centerIn: parent
        plan: root.plan
        coverage: root.coverage
        onAccepted: sidePanel.showPlan()
        onClosed: root.takeFocus()
    }

    EnableCommandsDialog {
        id: enableDialog

        anchors.centerIn: parent
        commands: droneCommands
        onClosed: root.takeFocus()
    }

    FlyDialog {
        id: flyDialog

        anchors.centerIn: parent
        commands: droneCommands
        hasRoute: root.plan.route.length > 0
        highestM: root.flight.altitudeLimitM
        onClosed: root.takeFocus()
    }

    ConnectDialog {
        id: connectDialog

        anchors.centerIn: parent
        link: root.link
        space: recordingSpace
        camera: liveVideo
        onClosed: root.takeFocus()
    }

    VideoAddressDialog {
        id: videoAddressDialog

        anchors.centerIn: parent
        camera: liveVideo
        onClosed: root.takeFocus()
    }

    Shortcut {
        sequences: [StandardKey.Open]
        enabled: !root.link.active
        onActivated: openDialog.open()
    }

    Connections {
        target: root.flight

        function onFlightChanged() {
            map.cancelOutline()
            map.showPath(root.flight.track)
            root.mapFollows = true
        }
        function onPositionChanged() {
            if (root.flight.live && root.mapFollows && root.flight.coordinate.isValid)
                map.showCoordinate(root.flight.coordinate)
        }
    }

    Connections {
        target: root.language

        function onCodeChanged() {
            root.flight.retranslate()
            root.coverage.retranslate()
            trackColors.retranslate()
            root.plan.retranslate()
            routeHeights.retranslate()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 1

        TopBar {
            flight: root.flight
            link: root.link
            language: root.language
            video: flightVideo
            hasVideo: flightVideo.any
            videoOpen: videoPanel.open
            Layout.fillWidth: true
            onVideoRequested: {
                if (flightVideo.any)
                    videoPanel.open = !videoPanel.open
                else if (root.link.active)
                    videoAddressDialog.open()
                else
                    videoDialog.open()
            }
            onMenuClosed: {
                if (!aboutDialog.visible && !limitsDialog.visible)
                    root.takeFocus()
            }
            onAboutRequested: aboutDialog.open()
            onOpenRequested: openDialog.open()
            onConnectRequested: connectDialog.open()
            onLimitsRequested: limitsDialog.open()
            onReportRequested: {
                reportDialog.selectedFile = reportDialog.currentFolder + "/" + report.suggestedName()
                reportDialog.open()
            }
        }
        RowLayout {
            spacing: 1

            SidePanel {
                id: sidePanel

                flight: root.flight
                coverage: root.coverage
                plan: root.plan
                search: hintSearch
                hasVideo: flightVideo.any
                Layout.fillHeight: true
                onEventSelected: index => root.showEvent(index)
                onEditingFinished: root.takeFocus()
                onGapSelected: index => {
                    const coordinate = root.coverage.gaps[index].coordinate
                    root.mapFollows = false
                    map.showCoordinate(coordinate)
                    root.coverage.selectPlace(coordinate)
                }
                onHintSelected: number => root.showHint(number)
                onModelRequested: modelDialog.open()
                onMarkerSelected: index => root.showMarker(index)
                onMarkerEditRequested: index => markerDialog.edit(index)
                onOutlineRequested: {
                    root.coverage.clearPlace()
                    root.draw(FlightMap.Site)
                }
                commands: droneCommands
                exchange: planExchange
                comparison: planComparison
                heights: routeHeights
                connected: root.link.active && droneCommands.supported
                onSendRouteRequested: planDialog.ask(PlanDialog.SendRoute)
                onReadRouteRequested: {
                    if (root.plan.route.length > 0)
                        planDialog.ask(PlanDialog.ReadRoute)
                    else
                        planExchange.readRoute()
                }
                onStartRouteRequested: planDialog.ask(PlanDialog.StartRoute)
                onSiteRouteRequested: corners => siteRouteDialog.ask(corners)
                onRouteAlongRequested: path => siteRouteDialog.askAlong(path)
                onGapRouteRequested: siteRouteDialog.askForGaps()
                onAddFlightRequested: addFlightDialog.open()
                onSendFenceRequested: planDialog.ask(PlanDialog.SendFence)
                onPlanOpened: {
                    if (!root.flight.loaded)
                        root.showPlan()
                }
                onRouteRequested: root.draw(FlightMap.Route)
                onFenceRequested: root.draw(FlightMap.Fence)
                onOpenPlanRequested: openPlanDialog.open()
                onSavePlanRequested: savePlanDialog.open()
                onMarkerRequested: root.draw(FlightMap.Marker)
                onLineRequested: root.draw(FlightMap.Line)
                onAreaRequested: root.draw(FlightMap.Area)
                onLineSelected: index => {
                    root.mapFollows = false
                    map.showPath(root.plan.lines[index].path)
                }
                onMomentSelected: timeS => {
                    root.flight.seek(timeS)
                    root.showMoment(timeS, root.flight.coordinate)
                }
                onRoutePointSelected: index => {
                    root.mapFollows = false
                    map.showCoordinate(root.plan.route[index].coordinate)
                }
            }
            ColumnLayout {
                spacing: 1

                SplitView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    handle: Rectangle {
                        implicitWidth: 5
                        color: SplitHandle.pressed || SplitHandle.hovered ? Theme.accent : Theme.border
                    }

                    FlightMap {
                        id: map

                        objectName: "flightMap"
                        markers: root.flight.events
                        vehicle: root.flight.coordinate
                        // While the operator looks at the past, the drone flies on.
                        vehicleNow: root.flight.live && !root.flight.following ? root.flight.latestCoordinate
                                                                              : QtPositioning.coordinate()
                        headingDeg: isNaN(root.flight.headingDeg) ? 0 : root.flight.headingDeg
                        SplitView.fillWidth: true
                        SplitView.minimumWidth: 300
                        coverage: root.coverage.coverage
                        site: root.coverage.notes.site
                        cameraFrame: root.coverage.frame
                        place: root.coverage.place.coordinate
                        places: root.coverage.notes.markers
                        trackPieces: trackColors.pieces
                        trackTail: trackColors.tail
                        trackEdgeVisible: trackColors.legend.length > 0
                        trackVisible: root.mapOptions.trackVisible
                        markersVisible: root.mapOptions.eventsVisible
                        placesVisible: root.mapOptions.markersVisible
                        hints: hintSearch.hints
                        hintsVisible: root.mapOptions.hintsVisible
                        coverageVisible: root.mapOptions.coverageVisible
                        videoZone: root.coverage.videoZone
                        // The camera of a live flight films all the time, the zone is enough.
                        videoTracks: root.flight.live ? [] : flightVideo.tracks
                        videoZoneVisible: root.mapOptions.videoZoneVisible
                        cameraFrameVisible: root.mapOptions.cameraFrameVisible
                        backgroundBrightness: root.mapOptions.brightness
                        backgroundContrast: root.mapOptions.contrast
                        backgroundSaturation: root.mapOptions.saturation
                        tileUrl: root.mapOptions.tileUrl || defaultTileUrl
                        maximumTileZoom: root.mapOptions.maximumZoom
                        attribution: root.mapOptions.tileUrl ? root.mapOptions.attribution : defaultAttribution
                        onMarkerClicked: index => root.seekOnly(root.flight.events[index].timeS)
                        onHintClicked: number => root.showHint(number)
                        onPlaceMarkerClicked: index => {
                            const marker = root.coverage.notes.markers[index]
                            root.seekOnly(marker.timeS)
                            root.coverage.selectPlace(marker.coordinate)
                        }
                        routePath: root.plan.routePath
                        wayThere: root.plan.wayThere
                        wayBack: root.plan.wayBack
                        fence: root.plan.fence
                        lines: root.plan.lines
                        planVisible: root.mapOptions.planVisible
                        routeEditable: sidePanel.routeOpen
                        onRoutePointMoved: (index, coordinate) => root.plan.movePoint(index, coordinate)
                        onMarkerPlaced: coordinate => {
                            root.coverage.selectPlace(coordinate)
                            // The click itself moves the keyboard focus to the map a little later.
                            Qt.callLater(root.addMarkerHere)
                        }
                        onOutlineFinished: (drawing, corners, closed) => {
                            if (drawing === FlightMap.Route)
                                root.plan.routePath = corners
                            else if (drawing === FlightMap.Fence)
                                root.plan.fence = corners
                            else if (drawing === FlightMap.Line || drawing === FlightMap.Area)
                                root.plan.addLine(corners, "", closed)
                            else
                                root.coverage.notes.site = corners
                        }
                        onClicked: root.takeFocus()
                        onDragged: root.mapFollows = false
                        onPlaceClicked: coordinate => {
                            if (root.flight.loaded)
                                root.coverage.selectPlace(coordinate)
                        }

                        IconButton {
                            id: mapButton

                            objectName: "mapButton"
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: Theme.spacing
                            visible: !map.outlining // in a narrow window the hint needs this place
                            text: qsTr("Map…")
                            icon.source: "icons/layers.svg"
                            // In one column with the commands.
                            width: commandPanel.visible ? commandPanel.buttonWidth : implicitWidth
                            implicitHeight: 40
                            onClicked: mapPanel.visible ? mapPanel.close() : mapPanel.open()

                            MapOptionsPanel {
                                id: mapPanel

                                y: mapButton.height + 4
                                options: root.mapOptions
                                hasVideo: flightVideo.any
                                onClosed: root.takeFocus()
                                onServerRequested: {
                                    close()
                                    serverDialog.open()
                                }
                                onElevationRequested: {
                                    close()
                                    elevationDialog.open()
                                }
                            }
                        }

                        CommandPanel {
                            id: commandPanel

                            anchors.left: mapButton.left
                            anchors.top: mapButton.bottom
                            anchors.topMargin: Theme.spacing / 2
                            visible: root.link.active && droneCommands.supported
                            columns: map.height < 400 ? 2 : 1
                            availableWidth: map.width - 2 * mapButton.x
                            commands: droneCommands
                            routeReady: planExchange.routeInDrone
                            onEnableRequested: enableDialog.open()
                            onTakeOffRequested: flyDialog.takeOff()
                            onRouteRequested: planDialog.ask(PlanDialog.StartRoute)
                            onCameraClosed: root.takeFocus()
                            onSteeringRequested: {
                                steeringPanel.open = !steeringPanel.open
                                root.takeFocus()
                            }
                        }
                        SteeringPanel {
                            id: steeringPanel

                            property bool open: false

                            objectName: "steeringPanel"
                            // In the middle, but not over the commands when there is room.
                            x: Math.max(0, Math.min(parent.width - width - Theme.spacing,
                                                    Math.max((parent.width - width) / 2,
                                                             commandPanel.x + commandPanel.buttonsWidth + Theme.spacing)))
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Theme.spacing * 2
                            z: 1
                            small: map.height < 370
                            visible: open && droneCommands.enabled
                            commands: droneCommands
                            keysReady: focusHolder.activeFocus
                            onCloseRequested: {
                                open = false
                                root.takeFocus()
                            }
                        }
                        IconButton {
                            objectName: "followButton"
                            anchors.left: mapButton.right
                            anchors.top: mapButton.top
                            anchors.leftMargin: Theme.spacing / 2
                            visible: mapButton.visible && root.flight.live && !root.mapFollows
                            implicitHeight: mapButton.implicitHeight
                            text: qsTr("Follow the drone")
                            icon.source: "icons/locate-fixed.svg"
                            onClicked: root.mapFollows = true
                        }

                        PlaceCard {
                            coverage: root.coverage
                            visible: root.coverage.place.coordinate.isValid
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Theme.spacing
                            maximumHeight: parent.height - 4 * Theme.spacing
                            canFly: droneCommands.canFly
                            canAim: droneCommands.canAim
                            onWatchRequested: droneCommands.watchPlace(root.coverage.place.coordinate)
                            onFlyRequested: flyDialog.flyTo(root.coverage.place.coordinate, root.flight.latestCoordinate)
                            onMomentSelected: timeS => root.flight.seek(timeS)
                            onMarkerRequested: root.addMarkerHere()
                        }

                        TrackLegend {
                            objectName: "trackLegend"
                            anchors.left: parent.left
                            anchors.bottom: accuracyNote.visible ? accuracyNote.top : parent.bottom
                            anchors.margins: Theme.spacing / 2
                            visible: trackColors.legend.length > 0 && root.mapOptions.trackVisible
                            legend: trackColors.legend
                            title: trackColors.colorBy === TrackColors.Altitude ? qsTr("Height above takeoff point")
                                 : trackColors.colorBy === TrackColors.Speed ? qsTr("Speed")
                                 : qsTr("GPS error, estimated by the receiver")
                        }

                        Label {
                            id: accuracyNote

                            objectName: "accuracyNote"
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            // Never over the credit line of the map.
                            anchors.bottomMargin: implicitWidth > map.width - map.creditSize.width
                                                  ? map.creditSize.height : 0
                            width: Math.min(implicitWidth, map.width)
                            wrapMode: Text.Wrap
                            visible: root.coverage.available
                            padding: 4
                            text: root.coverage.zoomNotReported
                                  ? qsTr("The camera was zoomed and its view angle is not known: the filmed area may be wrong")
                                : root.coverage.groundKnown ? qsTr("Ground heights are usually exact to several metres")
                                : root.coverage.groundLoading ? qsTr("Loading the ground heights…")
                                : root.coverage.groundNotLoaded
                                  ? qsTr("Flat ground assumed: the ground heights could not be loaded")
                                : root.coverage.missingElevationFile !== ""
                                  ? qsTr("Flat ground assumed: the folder has no file %1").arg(root.coverage.missingElevationFile)
                                : qsTr("Flat ground assumed: on slopes the error can be large")
                            font.pixelSize: Theme.fontSmall
                            color: root.coverage.zoomNotReported ? Theme.warning : Theme.text
                            background: Rectangle {
                                color: Theme.panel
                                opacity: 0.85
                            }
                        }

                        Pane {
                            id: mapNote

                            readonly property bool asksForData: root.link.active && droneCommands.supported
                                                                && !droneCommands.enabled && droneCommands.positionMissing

                            objectName: "nothingOnMapNote"
                            anchors.centerIn: parent
                            visible: (root.flight.onlyVideo || asksForData) && !root.flight.loading && root.flight.errorText === ""
                            padding: Theme.spacing
                            width: Math.min(320, map.width - 2 * Theme.spacing)

                            contentItem: Label {
                                text: mapNote.asksForData
                                    ? qsTr("The drone is heard, but it does not send its position. Press “Commands…”, and the "
                                           + "program will ask for it.")
                                    : root.flight.live
                                    ? qsTr("The camera is on, but nothing comes from a drone on port %1, so nothing can "
                                           + "be shown on the map.").arg(root.link.port)
                                    : qsTr("This video has no telemetry, so nothing can be shown on the map. If there is "
                                           + "a log of the flight, open it and add the video to it.")
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                            }
                        }
                        Pane {
                            anchors.centerIn: parent
                            visible: root.flight.loading || root.flight.errorText !== ""
                                || (!root.flight.loaded && (root.flight.live || !sidePanel.planOpen))
                            padding: Theme.spacing * 2
                            z: 1

                            ColumnLayout {
                                spacing: Theme.spacing

                                Label {
                                    objectName: "statusText"
                                    text: root.flight.loading
                                            ? (root.flight.loadingPart > 0
                                               ? qsTr("Reading the video, %1%").arg(Math.floor(root.flight.loadingPart * 100))
                                               : qsTr("Reading the log…"))
                                        : root.flight.errorText !== "" ? root.flight.errorText
                                        : root.flight.live ? qsTr("Waiting for data from a drone on port %1…").arg(root.link.port)
                                        : qsTr("Open a flight log or a video, or connect to a drone")
                                    font.pixelSize: Theme.fontNormal
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    Layout.maximumWidth: 360
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                RowLayout {
                                    visible: !root.flight.loading
                                    spacing: Theme.spacing
                                    Layout.alignment: Qt.AlignHCenter

                                    Button {
                                        focusPolicy: Qt.TabFocus
                                        text: qsTr("Open log…")
                                        visible: !root.link.active
                                        onClicked: openDialog.open()
                                    }
                                    Button {
                                        focusPolicy: Qt.TabFocus
                                        text: qsTr("Connect…")
                                        visible: !root.link.active && root.flight.errorText === ""
                                        onClicked: connectDialog.open()
                                    }
                                    Button {
                                        objectName: "closeErrorButton"
                                        focusPolicy: Qt.TabFocus
                                        text: qsTr("Close")
                                        visible: root.flight.errorText !== "" && (root.flight.loaded || root.flight.live)
                                        onClicked: root.flight.clearError()
                                    }
                                }
                            }
                        }
                    }
                    VideoPanel {
                        id: videoPanel

                        property bool open: false

                        objectName: "videoPanel"
                        visible: open && flightVideo.any
                        flight: root.flight
                        video: flightVideo
                        watched: watchedVideo
                        coverage: root.coverage
                        search: hintSearch
                        SplitView.preferredWidth: parent.width * (root.flight.onlyVideo ? 0.7 : 0.45)
                        SplitView.minimumWidth: 280
                        onCloseRequested: {
                            open = false
                            root.takeFocus()
                        }
                        onAddVideoRequested: videoDialog.open()
                        onAddressRequested: videoAddressDialog.open()
                        onSavePictureRequested: {
                            if (root.flight.playing)
                                root.flight.togglePlaying()
                            pictureDialog.selectedFile = pictureDialog.currentFolder + "/" + pictureExport.suggestedName()
                            pictureDialog.open()
                        }
                        onSaveSeriesRequested: picturesDialog.ask()
                        onSearchRequested: sidePanel.showObjects()
                        onEditingFinished: root.takeFocus()
                    }
                }
                AlertStrip {
                    objectName: "alertStrip"
                    alerts: flightAlerts
                    Layout.fillWidth: true
                    onAlertSelected: (timeS, coordinate) => root.showMoment(timeS, coordinate)
                }
                DiskStrip {
                    objectName: "diskStrip"
                    space: recordingSpace
                    Layout.fillWidth: true
                }
                ReadoutBar {
                    flight: root.flight
                    Layout.fillWidth: true
                }
            }
        }
        Timeline {
            flight: root.flight
            videoSpans: flightVideo.spans
            watchedSpans: watchedVideo.spans
            newestWatchedS: watchedVideo.newestStartS
            hintGroups: hintSearch.groups
            Layout.fillWidth: true
        }
    }
}
