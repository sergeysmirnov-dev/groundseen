// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Flies a live drone by hand. The drone stops when both sticks are released, when the window
// loses the focus and when the panel closes.
Pane {
    id: root

    required property DroneCommands commands

    // Another program may take the mouse while a stick is held.
    readonly property bool windowActive: Window.active
    readonly property bool held: heightStick.held || moveStick.held

    signal closeRequested()

    function letGo() {
        heightStick.letGo()
        moveStick.letGo()
    }

    function steer() {
        if (held)
            commands.steer(moveStick.along, moveStick.across, heightStick.along, heightStick.across)
        else
            commands.release()
    }

    padding: Theme.spacing
    onWindowActiveChanged: letGo()
    onVisibleChanged: letGo()
    onHeldChanged: steer()

    Connections {
        target: root.commands

        // The drone got another command or left the mode.
        function onSteeringChanged() {
            if (!root.commands.steering)
                root.letGo()
        }
    }

    component Caption: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
        horizontalAlignment: Text.AlignHCenter
        Layout.alignment: Qt.AlignHCenter
    }

    RowLayout {
        spacing: Theme.spacing * 2

        ColumnLayout {
            Caption {
                text: qsTr("Up")
            }
            Stick {
                id: heightStick

                objectName: "heightStick"
                enabled: root.commands.canSteer
                onAcrossChanged: root.steer()
                onAlongChanged: root.steer()
            }
            Caption {
                text: qsTr("Turn · Down · Turn")
            }
        }
        ColumnLayout {
            spacing: Theme.spacing / 2
            Layout.preferredWidth: 200

            Label {
                objectName: "steeringHint"
                text: root.commands.canSteer ? qsTr("Drag a stick. Release it and the drone stops.")
                    : root.commands.canFly ? qsTr("The drone is busy with another mode. It will leave it and hover.")
                    : qsTr("The drone has to be in the air")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Button {
                objectName: "takeControlButton"
                visible: root.commands.canFly && !root.commands.canSteer
                focusPolicy: Qt.TabFocus
                text: qsTr("Take control")
                onClicked: root.commands.takeControl()
                Layout.fillWidth: true
            }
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
            Button {
                objectName: "closeSteeringButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: root.closeRequested()
                Layout.fillWidth: true
            }
        }
        ColumnLayout {
            Caption {
                text: qsTr("Forward")
            }
            Stick {
                id: moveStick

                objectName: "moveStick"
                enabled: root.commands.canSteer
                onAcrossChanged: root.steer()
                onAlongChanged: root.steer()
            }
            Caption {
                text: qsTr("Left · Back · Right")
            }
        }
    }
}
