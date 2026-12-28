// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import GroundSeen.Models

// Another source of the map background, for example satellite images with the user's own key.
Dialog {
    id: root

    required property MapOptions options

    readonly property string problem: urlField.text === "" ? "" : options.tileUrlProblem(urlField.text)

    title: qsTr("Map server")
    modal: true
    width: 480
    onAboutToShow: {
        urlField.text = options.tileUrl
        creditField.text = options.attribution
    }
    onOpened: urlField.forceActiveFocus()
    onAccepted: {
        options.attribution = creditField.text.trim()
        options.tileUrl = urlField.text
    }

    component Note: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    FolderDialog {
        id: folderDialog

        title: qsTr("Folder with map tiles")
        onAccepted: {
            const url = root.options.tileUrlOfFolder(selectedFolder)
            // Without tiles the plain folder stays in the field, together with the reason.
            urlField.text = url || selectedFolder + "/{z}/{x}/{y}.png"
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing / 2

        Note {
            text: qsTr("Address of the tiles, empty for OpenStreetMap")
        }
        RowLayout {
            spacing: Theme.spacing

            TextField {
                id: urlField

                objectName: "tileUrlField"
                placeholderText: "https://example.com/{z}/{x}/{y}.png?key=…"
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Folder…")
                onClicked: folderDialog.open()
            }
        }
        Label {
            objectName: "tileUrlProblem"
            visible: root.problem !== ""
            text: root.problem
            color: Theme.warning
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Note {
            text: qsTr("Credit line that the server asks to show")
            Layout.topMargin: Theme.spacing / 2
        }
        TextField {
            id: creditField

            objectName: "creditField"
            enabled: urlField.text !== ""
            Layout.fillWidth: true
        }
        Note {
            text: qsTr("The address and the key in it are saved on this computer as plain text and are sent only "
                       + "to that server. The server sees which places you look at.")
            Layout.topMargin: Theme.spacing / 2
        }
        Note {
            text: qsTr("For work without internet choose a folder with files named zoom/x/y.png. "
                       + "Map programs such as QGIS can make one.")
            Layout.topMargin: Theme.spacing / 2
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "saveServerButton"
            text: qsTr("Save")
            enabled: root.problem === ""
            opacity: enabled ? 1 : 0.5
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
