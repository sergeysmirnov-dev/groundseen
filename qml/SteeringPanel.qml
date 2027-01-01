// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Flies a live drone by hand, with the mouse or with the keyboard. The drone stops when everything
// is released, when the window loses the focus and when the panel closes.
OverlayPane {
    id: root

    required property DroneCommands commands
    // Keys are heard only while no field and no dialog needs them.
    required property bool keysReady
    // In a low window the panel gets smaller, so that its stop button stays on the screen.
    property bool small: false

    // Another program may take the mouse while a stick is held.
    readonly property bool windowActive: Window.active
    readonly property bool held: heightStick.held || moveStick.held
    property list<string> pressedLetters: []

    signal closeRequested()

    function letGo() {
        pressedLetters = []
        heightStick.letGo()
        moveStick.letGo()
    }

    function steer() {
        if (held)
            commands.steer(moveStick.along, moveStick.across, heightStick.along, heightStick.across)
        else
            commands.release()
    }

    // The letter on the key. With another alphabet the key in the same place counts.
    function letterOf(event): string {
        if (event.key >= Qt.Key_A && event.key <= Qt.Key_Z)
            return String.fromCharCode(event.key)
        const places = { 16: "Q", 17: "W", 18: "E", 30: "A", 31: "S", 32: "D", 44: "Z", 46: "C" }
        return places[event.nativeScanCode - (Qt.platform.os === "windows" ? 0 : 8)] ?? ""
    }

    // Returns whether the key belongs to the sticks.
    function takeKey(event, pressed: bool): bool {
        const letter = letterOf(event)
        if (!visible || !(heightStick.letters.includes(letter) || moveStick.letters.includes(letter)))
            return false
        if (event.isAutoRepeat)
            return true
        const others = pressedLetters.filter(other => other !== letter)
        pressedLetters = pressed && commands.canSteer && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))
            ? others.concat(letter) : others
        return true
    }

    padding: Theme.spacing
    onWindowActiveChanged: letGo()
    onKeysReadyChanged: pressedLetters = []
    onVisibleChanged: letGo()
    onHeldChanged: steer()

    Connections {
        target: root.commands

        // The drone got another command or left the mode.
        function onSteeringChanged() {
            if (!root.commands.steering)
                root.letGo()
        }
        function onChanged() {
            if (!root.commands.canSteer)
                root.pressedLetters = []
        }
    }

    ColumnLayout {
        spacing: Theme.spacing / 2

        RowLayout {
            spacing: Theme.spacing / 2

            Label {
                text: qsTr("Manual control")
                font.pixelSize: Theme.fontNormal
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            IconButton {
                objectName: "steeringStopButton"
                text: qsTr("Stop (space)")
                icon.source: "icons/circle-stop.svg"
                enabled: root.commands.canStop
                opacity: enabled ? 1 : 0.5
                onClicked: root.commands.stop()
            }
            ToolButton {
                objectName: "closeSteeringButton"
                focusPolicy: Qt.TabFocus
                text: "✕"
                Accessible.name: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }
        Label {
            objectName: "steeringHint"
            visible: !root.small
            text: root.commands.canSteer
                    ? (root.keysReady ? qsTr("Hold the keys or drag a stick. Let go and the drone stops.")
                                      : qsTr("Drag a stick. To use the keys, click the map first."))
                : root.commands.canFly ? qsTr("The drone is busy with another mode. It will leave it and hover.")
                : qsTr("The drone has to be in the air")
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            Layout.preferredWidth: sticks.implicitWidth
            Layout.fillWidth: true
        }
        GridLayout {
            id: sticks

            columns: 2
            columnSpacing: Theme.spacing

            Label {
                text: qsTr("Height and turn")
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                text: qsTr("Movement")
                Layout.alignment: Qt.AlignHCenter
            }
            Stick {
                id: heightStick

                objectName: "heightStick"
                small: root.small
                Layout.alignment: Qt.AlignHCenter
                enabled: root.commands.canSteer
                words: [qsTr("up"), qsTr("down"), qsTr("turn left"), qsTr("turn right")]
                letters: ["C", "Z", "Q", "E"]
                pressedLetters: root.pressedLetters
                onAcrossChanged: root.steer()
                onAlongChanged: root.steer()
            }
            Stick {
                id: moveStick

                objectName: "moveStick"
                small: root.small
                Layout.alignment: Qt.AlignHCenter
                enabled: root.commands.canSteer
                words: [qsTr("forward"), qsTr("back"), qsTr("left"), qsTr("right")]
                letters: ["W", "S", "A", "D"]
                pressedLetters: root.pressedLetters
                onAcrossChanged: root.steer()
                onAlongChanged: root.steer()
            }
        }
        Button {
            id: takeControlButton

            objectName: "takeControlButton"
            // In the place of the slider: the panel keeps its height.
            visible: root.commands.canFly && !root.commands.canSteer
            focusPolicy: Qt.TabFocus
            text: qsTr("Take control")
            onClicked: root.commands.takeControl()
            Layout.fillWidth: true
        }
        RowLayout {
            visible: !takeControlButton.visible
            spacing: Theme.spacing

            Label {
                text: qsTr("Speed up to %1 m/s").arg(root.commands.steeringSpeedMps)
                color: Theme.textMuted
                font.pixelSize: Theme.fontSmall
            }
            Slider {
                objectName: "steeringSpeed"
                focusPolicy: Qt.TabFocus
                from: 1
                to: 10
                stepSize: 1
                value: root.commands.steeringSpeedMps
                onMoved: root.commands.steeringSpeedMps = value
                Layout.fillWidth: true
            }
        }
    }
}
