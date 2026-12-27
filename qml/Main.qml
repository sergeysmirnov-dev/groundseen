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

    palette {
        window: Theme.panel
        windowText: Theme.text
        base: Theme.panel
        text: Theme.text
        button: Theme.panelRaised
        buttonText: Theme.text
        light: Theme.panelRaised
        midlight: Theme.border
        mid: Theme.border
        dark: Theme.text
        highlight: Theme.accent
        highlightedText: Theme.background
    }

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
    }

    Settings {
        property alias batteryLimitPercent: replay.batteryLimitPercent
        property alias altitudeLimitM: replay.altitudeLimitM
        property alias cameraFovDeg: coverageCheck.horizontalFovDeg
        property alias cameraFovFromLog: coverageCheck.fovFromLog
        property alias cameraWidthPx: coverageCheck.imageWidthPx
        property alias cameraHeightPx: coverageCheck.imageHeightPx
        property alias requiredCmPerPixel: coverageCheck.requiredCmPerPixel
    }

    ReviewScreen {
        anchors.fill: parent
        flight: replay
        coverage: coverageCheck
    }

    Component.onCompleted: {
        if (initialFile.toString() !== "")
            replay.open(initialFile)
    }
}
