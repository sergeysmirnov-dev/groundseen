// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models
import GroundSeen.Video

Dialog {
    id: root

    required property LiveLink link
    required property LiveVideo camera
    required property RecordingSpace space

    title: qsTr("Connect to a drone")
    modal: true
    width: 440
    onOpened: {
        addressText.text = root.link.addresses().join(", ")
        addressField.text = root.camera.address
        root.space.refresh()
    }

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
            text: qsTr("Video of the camera")
        }
        TextField {
            id: addressField

            readonly property bool fits: text === "" || root.camera.isAddress(text)

            objectName: "addressField"
            placeholderText: "rtsp://192.168.0.10:554/stream"
            selectByMouse: true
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
            text: qsTr("The video is optional: RTSP, RTMP, or a transport stream over UDP. The address is saved on "
                       + "this computer the way it is typed, also a password in it.")
            Layout.columnSpan: 2
        }
        Note {
            text: qsTr("The flight and the video are recorded to %1").arg(root.link.logFolder)
            Layout.columnSpan: 2
        }
        RowLayout {
            spacing: Theme.spacing
            Layout.columnSpan: 2

            Note {
                objectName: "spaceNote"
                text: qsTr("An hour of video usually takes 2 to 4 GB. The recordings take %1 GB now, %2 GB are free. "
                           + "Old ones are never deleted by the program.")
                      .arg(Theme.number(root.space.usedGb, 1)).arg(Theme.number(root.space.freeGb, 1))
                color: root.space.state === RecordingSpace.Enough ? Theme.textMuted : Theme.warning
            }
            Button {
                focusPolicy: Qt.TabFocus
                text: qsTr("Open the folder")
                onClicked: Qt.openUrlExternally(root.space.folderUrl)
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "connectButton"
            text: qsTr("Connect")
            enabled: addressField.fits
            opacity: enabled ? 1 : 0.5
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                root.camera.address = addressField.text
                root.link.start()
            }
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
