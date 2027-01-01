// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Buttons for a live drone and the answer to the last command.
GridLayout {
    id: root

    required property DroneCommands commands
    // The route of the screen is in the drone and can be flown.
    required property bool routeReady

    signal enableRequested()
    signal takeOffRequested()
    signal routeRequested()
    signal cameraClosed()
    signal steeringRequested()

    columns: 1
    rowSpacing: Theme.spacing / 2
    columnSpacing: rowSpacing

    component CommandButton: IconButton {
        opacity: enabled ? 1 : 0.5
        Layout.fillWidth: true
    }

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
    Label {
        objectName: "commandStatus"
        visible: text !== ""
        text: root.commands.statusText
        color: root.commands.failed ? Theme.warning : Theme.text
        padding: 6
        wrapMode: Text.Wrap
        Layout.columnSpan: root.columns
        Layout.fillWidth: true
        Layout.maximumWidth: 200 * root.columns
        background: Rectangle {
            color: Theme.panel
        }

        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: root.commands.clearStatus()
        }
    }
}
