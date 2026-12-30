// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import GroundSeen.Models

// Where the heights of the ground come from.
Dialog {
    id: root

    required property MapOptions options

    property string problem: ""

    function useFolder(folder: url) {
        const path = options.elevationPathOf(folder)
        problem = path === "" ? qsTr("There are no .hgt files in this folder.") : ""
        if (path !== "")
            options.elevationFolder = path
    }

    title: qsTr("Ground heights")
    modal: true
    width: 480
    onAboutToShow: problem = ""

    component Note: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    FolderDialog {
        id: folderDialog

        title: qsTr("Folder with .hgt files")
        onAccepted: root.useFolder(selectedFolder)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        Label {
            objectName: "elevationState"
            text: root.options.elevationFolder !== "" ? root.options.elevationFolder
                : root.options.heightsFromInternet ? qsTr("The heights are loaded for the area of each flight and kept.")
                : qsTr("The ground is considered flat, as high as the takeoff point. On slopes the filmed area is wrong then.")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        CheckBox {
            id: internetBox

            objectName: "heightsFromInternetBox"
            visible: root.options.elevationFolder === ""
            focusPolicy: Qt.TabFocus
            text: qsTr("Load from the internet")
            checked: root.options.heightsFromInternet
            onToggled: root.options.heightsFromInternet = checked
        }
        RowLayout {
            spacing: Theme.spacing

            Button {
                focusPolicy: Qt.TabFocus
                text: qsTr("Choose a folder…")
                onClicked: folderDialog.open()
            }
            Button {
                objectName: "flatGroundButton"
                focusPolicy: Qt.TabFocus
                visible: root.options.elevationFolder !== ""
                text: qsTr("Do not use")
                onClicked: root.options.elevationFolder = ""
            }
        }
        Label {
            objectName: "elevationProblem"
            visible: text !== ""
            text: root.problem
            color: Theme.warning
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Note {
            visible: internetBox.visible
            text: qsTr("About 0.1 MB for 7 x 7 km. The server sees which squares are asked for, the same as with the map. "
                       + "Source: %1.").arg("<a href=\"https://github.com/tilezen/joerd/blob/master/docs/attribution.md\">Terrain Tiles</a>")
            textFormat: Text.StyledText
            linkColor: Theme.accent
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
        Note {
            text: qsTr("For work without internet choose a folder. The files have the names of their places, for example "
                       + "N44E020.hgt, and the format of the SRTM mission.")
        }
        Note {
            text: qsTr("The heights are those of the ground or of dense forest and roofs, usually exact to several "
                       + "metres and worse in mountains. They do not replace a look at the place before a flight.")
        }
    }

    footer: DialogButtonBox {
        Button {
            text: qsTr("Close")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
