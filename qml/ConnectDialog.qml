// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

Dialog {
    id: root

    required property LiveLink link

    title: qsTr("Connect to a drone")
    modal: true
    width: 440
    onOpened: addressText.text = root.link.addresses().join(", ")

    Connections {
        target: root.link

        function onActiveChanged() {
            if (root.link.active)
                root.close()
        }
    }

    component Note: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    GridLayout {
        anchors.fill: parent
        columns: 2
        columnSpacing: Theme.spacing * 2
        rowSpacing: Theme.spacing

        Label {
            text: qsTr("UDP port")
        }
        SpinBox {
            objectName: "portBox"
            from: 1
            to: 65535
            editable: true
            value: root.link.port
            // A port is a name, not an amount: no spaces between the digits.
            textFromValue: value => value.toString()
            onValueModified: root.link.port = value
        }
        Label {
            text: qsTr("This computer")
        }
        Label {
            id: addressText

            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label {
            objectName: "linkProblem"
            visible: text !== ""
            text: root.link.problem === "" ? "" : qsTr("Cannot use this port: %1").arg(root.link.problem)
            color: Theme.warning
            wrapMode: Text.Wrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }
        Note {
            text: qsTr("Set the radio, the companion computer or the simulator to send MAVLink to this port. "
                       + "The program only listens: nothing is sent to the drone until you turn on the commands.")
            Layout.columnSpan: 2
        }
        Note {
            text: qsTr("The flight is recorded to %1").arg(root.link.logFolder)
            Layout.columnSpan: 2
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "connectButton"
            text: qsTr("Connect")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: root.link.start()
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
