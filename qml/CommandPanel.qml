// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Buttons for a live drone and the answer to the last command.
ColumnLayout {
    id: root

    required property DroneCommands commands

    signal enableRequested()
    signal takeOffRequested()

    spacing: Theme.spacing / 2

    component CommandButton: Button {
        focusPolicy: Qt.TabFocus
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
        onClicked: root.takeOffRequested()
    }
    CommandButton {
        objectName: "stopButton"
        visible: root.commands.enabled
        enabled: root.commands.canStop
        text: qsTr("Stop")
        onClicked: root.commands.stop()
    }
    CommandButton {
        objectName: "returnButton"
        visible: root.commands.enabled
        enabled: root.commands.canStop
        text: qsTr("Return")
        onClicked: root.commands.returnHome()
    }
    Label {
        objectName: "commandStatus"
        visible: text !== ""
        text: root.commands.statusText
        color: root.commands.failed ? Theme.warning : Theme.text
        padding: 6
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.maximumWidth: 200
        background: Rectangle {
            color: Theme.panel
        }

        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: root.commands.clearStatus()
        }
    }
}
