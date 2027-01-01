// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import GroundSeen.Models

// Saves many pictures of the video for a program that builds maps.
Dialog {
    id: root

    required property PictureExport pictures
    required property CoverageCheck coverage

    function ask() {
        pictures.prepare()
        open()
    }

    title: qsTr("Pictures for a map")
    modal: true
    width: 460

    component Paragraph: Label {
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    FolderDialog {
        id: folderDialog

        title: qsTr("Where to make a folder for the pictures")
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        onAccepted: root.pictures.start(selectedFolder)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        Paragraph {
            text: qsTr("Saves pictures as JPEG files with the place, the height and the time. Programs that "
                       + "make maps from photos can put them together.")
        }
        RowLayout {
            enabled: !root.pictures.running
            spacing: Theme.spacing

            Label {
                text: qsTr("One picture every, m")
                Layout.fillWidth: true
            }
            SpinBox {
                objectName: "pictureStepBox"
                from: 1
                to: 1000
                editable: true
                value: Math.round(root.pictures.stepM)
                onValueModified: root.pictures.stepM = value
            }
        }
        CheckBox {
            objectName: "onlySiteBox"
            visible: root.coverage.notes.site.length > 0
            enabled: !root.pictures.running
            focusPolicy: Qt.TabFocus
            text: qsTr("Only pictures that show the survey area")
            checked: root.pictures.onlySite
            onToggled: root.pictures.onlySite = checked
        }
        Paragraph {
            objectName: "pictureCount"
            text: root.pictures.count > 0 ? qsTr("Pictures: %1").arg(root.pictures.count)
                                          : qsTr("The video has no pictures from the air with a known position.")
            color: root.pictures.count > 0 ? Theme.text : Theme.warning
        }
        Paragraph {
            text: qsTr("The suggested step leaves 80% of a picture in the next one. The horizontal view angle, %1°, is "
                       + "written into the files too. Change it in the Coverage tab.")
                      .arg(Theme.number(root.coverage.currentFovDeg, 0))
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
        ProgressBar {
            visible: root.pictures.running
            value: root.pictures.progress
            Layout.fillWidth: true
        }
        RowLayout {
            visible: !root.pictures.running && root.pictures.resultText !== ""
            spacing: Theme.spacing

            Paragraph {
                objectName: "pictureResult"
                text: root.pictures.resultText
            }
            Button {
                visible: root.pictures.folder.toString() !== ""
                focusPolicy: Qt.TabFocus
                text: qsTr("Open the folder")
                onClicked: Qt.openUrlExternally(root.pictures.folder)
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "savePicturesButton"
            text: root.pictures.running ? qsTr("Stop") : qsTr("Save…")
            enabled: root.pictures.running || root.pictures.count > 0
            opacity: enabled ? 1 : 0.5
            // Not a role that closes the window: the progress is shown here.
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: root.pictures.running ? root.pictures.stop() : folderDialog.open()
        }
        Button {
            text: qsTr("Close")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
