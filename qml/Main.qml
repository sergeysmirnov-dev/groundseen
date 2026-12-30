// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtCore
import QtQuick
import GroundSeen.Models

Window {
    id: root

    property url initialFile

    width: 1280
    height: 800
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    title: Application.name
    color: Theme.border

    palette: Theme.controls

    FlightReplay {
        id: replay
    }

    FlightNotes {
        id: flightNotes

        flight: replay
    }

    CoverageCheck {
        id: coverageCheck

        notes: flightNotes
        elevationFolder: mapLook.elevationSource
    }

    FlightPlan {
        id: flightPlan

        heightLimitM: replay.altitudeLimitM
        start: replay.routeStart
        home: replay.takeoffCoordinate
    }

    LiveLink {
        id: liveLink

        flight: replay
    }

    Language {
        id: speech
    }

    MapOptions {
        id: mapLook

        heightsFromInternet: true
    }

    Settings {
        property alias language: speech.code
        property alias livePort: liveLink.port
        property alias cameraAddress: reviewScreen.cameraAddress
        property alias batteryLimitPercent: replay.batteryLimitPercent
        property alias altitudeLimitM: replay.altitudeLimitM
        property alias cameraFovDeg: coverageCheck.horizontalFovDeg
        property alias cameraFovFromLog: coverageCheck.fovFromLog
        property alias cameraWidthPx: coverageCheck.imageWidthPx
        property alias cameraHeightPx: coverageCheck.imageHeightPx
        property alias requiredCmPerPixel: coverageCheck.requiredCmPerPixel
        // The layers are not saved: a hidden one would look like missing data next time.
        property alias trackColorBy: mapLook.trackColorBy
        property alias mapBrightness: mapLook.brightness
        property alias mapContrast: mapLook.contrast
        property alias mapSaturation: mapLook.saturation
        property alias mapTileUrl: mapLook.tileUrl
        property alias mapAttribution: mapLook.attribution
        property alias elevationFolder: mapLook.elevationFolder
        property alias heightsFromInternet: mapLook.heightsFromInternet
        property alias peopleModel: reviewScreen.peopleModel
        property alias leastHintPercent: reviewScreen.leastHintPercent
    }

    ReviewScreen {
        id: reviewScreen

        anchors.fill: parent
        flight: replay
        coverage: coverageCheck
        plan: flightPlan
        link: liveLink
        mapOptions: mapLook
        language: speech
    }

    Component.onCompleted: {
        if (initialFile.toString() !== "")
            replay.open(initialFile)
    }
}
