// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Turns the camera of a live drone.
Popup {
    id: root

    required property DroneCommands commands

    width: 280
    padding: Theme.spacing
    onOpened: {
        pitchSlider.value = commands.cameraPitchDeg
        yawSlider.value = commands.cameraYawDeg
    }

    onClosed: commands.zoomCamera(0)

    background: Rectangle {
        color: Theme.panel
        border.color: Theme.border
    }

    function aim(pitchDeg: real, yawDeg: real) {
        pitchSlider.value = pitchDeg
        yawSlider.value = yawDeg
        commands.aimCamera(pitchDeg, yawDeg)
    }

    // Sends the angle when the handle is released, not on the way to it.
    component AngleSlider: Slider {
        stepSize: 1
        focusPolicy: Qt.TabFocus
        Layout.fillWidth: true
        onPressedChanged: {
            if (!pressed)
                root.commands.aimCamera(pitchSlider.value, yawSlider.value)
        }
    }

    // Zooms while it is held.
    component ZoomButton: Button {
        required property int direction

        focusPolicy: Qt.NoFocus
        Layout.fillWidth: true
        onPressedChanged: root.commands.zoomCamera(pressed ? direction : 0)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing / 2

        Label {
            objectName: "cameraNow"
            text: qsTr("Now %1° up or down, %2° to the side").arg(root.commands.cameraPitchDeg)
                                                            .arg(root.commands.cameraYawDeg)
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label {
            text: qsTr("Up or down: %1°").arg(pitchSlider.value)
        }
        AngleSlider {
            id: pitchSlider

            objectName: "pitchSlider"
            from: -90
            to: 30
        }
        Label {
            text: qsTr("To the side: %1°").arg(yawSlider.value)
        }
        AngleSlider {
            id: yawSlider

            objectName: "yawSlider"
            from: -180
            to: 180
        }
        RowLayout {
            spacing: Theme.spacing / 2

            Button {
                objectName: "cameraDownButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Down")
                onClicked: root.aim(-90, 0)
                Layout.fillWidth: true
            }
            Button {
                objectName: "cameraForwardButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Forward")
                onClicked: root.aim(0, 0)
                Layout.fillWidth: true
            }
        }
        Label {
            objectName: "zoomText"
            text: root.commands.viewAngleDeg > 0 && !root.commands.zoomNotReported
                  ? qsTr("Zoom, the camera sees %1°").arg(root.commands.viewAngleDeg)
                  : root.commands.zoomPercent >= 0 ? qsTr("Zoom %1%").arg(root.commands.zoomPercent) : qsTr("Zoom")
        }
        RowLayout {
            spacing: Theme.spacing / 2

            ZoomButton {
                objectName: "cameraZoomOutButton"
                direction: -1
                text: qsTr("− Zoom out")
            }
            ZoomButton {
                objectName: "cameraZoomInButton"
                direction: 1
                text: qsTr("+ Zoom in")
            }
        }
        Label {
            objectName: "zoomNote"
            text: root.commands.zoomNotReported
                  ? qsTr("The camera does not report its zoom, so the filmed area on the map may be wrong.")
                  : qsTr("Hold a button to zoom.")
            color: root.commands.zoomNotReported ? Theme.warning : Theme.textMuted
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
}
