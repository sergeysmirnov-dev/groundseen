// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Video

// For a camera that is turned on, or found out, when the drone is already in the air.
Dialog {
    id: root

    required property LiveVideo camera

    title: qsTr("Video of the camera")
    modal: true
    width: 440
    onOpened: {
        addressField.text = root.camera.address
        addressField.forceActiveFocus()
    }

    function connect() {
        root.camera.address = addressField.text
        root.camera.start()
        root.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        TextField {
            id: addressField

            readonly property bool fits: root.camera.isAddress(text)

            objectName: "addressField"
            placeholderText: "rtsp://192.168.0.10:554/stream"
            selectByMouse: true
            onAccepted: {
                if (fits)
                    root.connect()
            }
            Layout.fillWidth: true
        }
        PanelNote {
            text: qsTr("RTSP, RTMP, or a transport stream over UDP. The address is saved on this computer the way it is "
                       + "typed, also a password in it. The video is recorded together with the flight.")
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "startVideoButton"
            text: qsTr("Connect")
            enabled: addressField.fits
            opacity: enabled ? 1 : 0.5
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: root.connect()
        }
        Button {
            objectName: "stopVideoButton"
            visible: root.camera.active
            text: qsTr("Turn off")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                root.camera.stop()
                root.close()
            }
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
