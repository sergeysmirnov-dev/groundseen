// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Shown once for every connection, before anything is sent to the drone.
Dialog {
    id: root

    required property DroneCommands commands

    title: qsTr("Commands to the drone")
    modal: true
    width: 460
    onAccepted: commands.enable()

    component Paragraph: Label {
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        Paragraph {
            text: qsTr("This is a demo program. The commands were tried only with a simulator and never with a real "
                       + "aircraft. If you send them to one, you do so at your own risk: the author is not liable for "
                       + "crashes, damage or injury.")
            color: Theme.warning
        }
        Paragraph {
            text: qsTr("Keep the remote control at hand. After \"Stop\" the drone hovers and ignores the sticks until "
                       + "the mode is changed on the remote control.")
        }
        Paragraph {
            text: qsTr("From now on the drone hears this station. If the connection ends, the drone may return or land "
                       + "by itself: this depends on its settings.")
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "acceptCommandsButton"
            text: qsTr("I understand, turn on")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
