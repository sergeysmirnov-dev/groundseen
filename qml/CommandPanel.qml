// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Buttons for a live drone, and next to them the answer to the last command.
RowLayout {
    id: root

    required property DroneCommands commands
    // The route of the screen is in the drone and can be flown.
    required property bool routeReady

    signal enableRequested()
    signal takeOffRequested()
    signal routeRequested()
    signal cameraClosed()
    signal steeringRequested()

    property int columns: 1
    // For the buttons and the answer.
    property real availableWidth: 600
    readonly property real buttonsWidth: buttons.width
    // The widest of all buttons, also of the hidden ones: the column keeps its width when they come and go.
    readonly property real buttonWidth: Math.max(...buttons.children.map(button => button.implicitWidth))

    spacing: Theme.spacing / 2

    component CommandButton: IconButton {
        implicitHeight: 40 // pressed in a hurry
        Layout.preferredWidth: root.buttonWidth
    }

    GridLayout {
        id: buttons

        columns: root.columns
        rowSpacing: root.spacing
        columnSpacing: root.spacing
        Layout.alignment: Qt.AlignTop

        CommandButton {
            objectName: "enableCommandsButton"
            visible: !root.commands.enabled
            text: qsTr("Commands…")
            onClicked: root.enableRequested()
        }
        CommandButton {
            objectName: "takeOffButton"
            visible: root.commands.enabled
            enabled: root.commands.canTakeOff
            text: qsTr("Take off…")
            icon.source: "icons/arrow-up-from-line.svg"
            onClicked: root.takeOffRequested()
        }
        CommandButton {
            objectName: "flyRouteButton"
            visible: root.commands.enabled && root.routeReady
            enabled: !root.commands.flyingRoute && (root.commands.canTakeOff || root.commands.canFly)
            text: qsTr("Fly the route…")
            icon.source: "icons/route.svg"
            onClicked: root.routeRequested()
        }
        CommandButton {
            objectName: "stopButton"
            visible: root.commands.enabled
            enabled: root.commands.canStop
            text: qsTr("Stop")
            icon.source: "icons/circle-stop.svg"
            onClicked: root.commands.stop()
        }
        CommandButton {
            objectName: "returnButton"
            visible: root.commands.enabled
            enabled: root.commands.canStop
            text: qsTr("Return")
            icon.source: "icons/house.svg"
            onClicked: root.commands.returnHome()
        }
        CommandButton {
            objectName: "steeringButton"
            visible: root.commands.enabled
            enabled: root.commands.canFly
            text: qsTr("Manual control…")
            icon.source: "icons/gamepad-2.svg"
            onClicked: root.steeringRequested()
        }
        CommandButton {
            id: cameraButton

            objectName: "cameraButton"
            visible: root.commands.canAim
            text: qsTr("Camera…")
            icon.source: "icons/camera.svg"
            onClicked: cameraPopup.visible ? cameraPopup.close() : cameraPopup.open()

            CameraPopup {
                id: cameraPopup

                x: cameraButton.width + 4
                commands: root.commands
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                onClosed: root.cameraClosed()
            }
        }
    }
    Label {
        objectName: "commandStatus"
        visible: text !== ""
        text: root.commands.statusText
        color: root.commands.failed ? Theme.warning : root.commands.waiting ? Theme.accent : Theme.success
        padding: 6
        wrapMode: Text.Wrap
        Layout.alignment: Qt.AlignTop
        Layout.maximumWidth: Math.max(120, Math.min(280, root.availableWidth - buttons.width - root.spacing))
        background: Rectangle {
            color: Theme.panel
        }

        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: root.commands.clearStatus()
        }
    }
}
