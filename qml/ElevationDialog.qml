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
            text: root.options.elevationFolder === ""
                  ? qsTr("No folder is chosen: the ground is considered flat, as high as the takeoff point.")
                  : root.options.elevationFolder
            wrapMode: Text.Wrap
            Layout.fillWidth: true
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
            text: qsTr("The files have the names of their places, for example N44E020.hgt, and the format of the SRTM "
                       + "mission. The program downloads nothing by itself.")
        }
        Note {
            text: qsTr("The heights are those of the ground or of dense forest and roofs, usually exact to several "
                       + "metres. They do not replace a look at the place before a flight.")
        }
    }

    footer: DialogButtonBox {
        Button {
            text: qsTr("Close")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
