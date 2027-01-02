// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma Singleton

import QtQuick

QtObject {
    id: root

    readonly property color background: "#14181d"
    readonly property color panel: "#1c2229"
    readonly property color panelRaised: "#28303a"
    readonly property color border: "#343d48"
    readonly property color scrollBar: "#5a6675"

    readonly property color text: "#e6eaef"
    readonly property color textMuted: "#98a4b3"

    // Orange is reserved for warnings.
    readonly property color accent: "#4aa8ff"
    readonly property color warning: "#ffab3d"
    readonly property color success: "#4cc38a"
    readonly property color past: "#3a2c14" // behind numbers that are not the present ones

    // The plan of the next flight on the map.
    readonly property color route: "#ff6ac1"
    readonly property color fence: "#ffd93d"
    readonly property color line: "#00c2d1"

    // Where there may be a person.
    readonly property color hint: "#c6ff3d"

    // What is on a video: a white film. Colors already mean something else on the map.
    readonly property color film: "#dfe4ea"
    readonly property color filmText: "#14181d"
    readonly property color unwatched: "#5b6168"

    // The same word in every language, like on other players.
    readonly property string live: "Live"

    readonly property Palette controls: Palette {
        window: root.panel
        windowText: root.text
        base: root.panel
        text: root.text
        placeholderText: root.textMuted
        button: root.panelRaised
        buttonText: root.text
        light: root.panelRaised
        midlight: root.border
        mid: root.border
        dark: root.text
        // The same light text is used in the current row of a list, which is dark.
        highlight: "#3572b8"
        highlightedText: "#ffffff"
    }

    readonly property int spacing: 12
    readonly property int controlHeight: 32
    readonly property int fontSmall: 12
    readonly property int fontNormal: 14
    readonly property int fontLarge: 18

    //: Decimal mark
    readonly property string decimalMark: qsTr(".")

    function number(value: real, decimals: int): string {
        return value.toFixed(decimals).replace(".", decimalMark)
    }

    // Without the minus of a rounded -0.3.
    function whole(value: real): string {
        return String(Math.round(value))
    }

    function area(squareMeters: real): string {
        return squareMeters < 10000 ? qsTr("%1 m²").arg(Math.round(squareMeters))
                                    : qsTr("%1 ha").arg(number(squareMeters / 10000, 1))
    }

    function distance(meters: real): string {
        return meters < 10000 ? qsTr("%1 m").arg(Math.round(meters)) : qsTr("%1 km").arg(number(meters / 1000, 1))
    }

    function clock(seconds: real): string {
        if (seconds <= -1) // a video may begin before the flight
            return "−" + clock(-seconds)
        const whole = Math.max(Math.floor(seconds), 0)
        const hours = Math.floor(whole / 3600)
        const minutes = Math.floor(whole / 60) % 60
        const start = hours > 0 ? hours + ":" + String(minutes).padStart(2, "0") : String(minutes)
        return start + ":" + String(whole % 60).padStart(2, "0")
    }
}
