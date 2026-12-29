// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtPositioning
import GroundSeen.Models

// Name and note of a marker, a new one or one from the list.
Dialog {
    id: root

    required property FlightNotes notes

    property int markerIndex: -1 // -1 for a new marker
    property var coordinate: QtPositioning.coordinate()
    property real timeS: 0

    function add(coordinate: var, timeS: real) {
        markerIndex = -1
        root.coordinate = coordinate
        root.timeS = timeS
        nameField.text = qsTr("Marker %1").arg(notes.markers.length + 1)
        noteField.text = ""
        open()
    }

    function edit(index: int) {
        const marker = notes.markers[index]
        markerIndex = index
        coordinate = marker.coordinate
        timeS = marker.timeS
        nameField.text = marker.name
        noteField.text = marker.note
        open()
    }

    title: markerIndex < 0 ? qsTr("New marker") : qsTr("Marker %1").arg(markerIndex + 1)
    modal: true
    width: 360
    onOpened: {
        nameField.forceActiveFocus()
        // Typing replaces the suggested name.
        if (markerIndex < 0)
            nameField.selectAll()
    }
    onAccepted: {
        if (markerIndex < 0)
            notes.addMarker(coordinate, timeS, nameField.text, noteField.text)
        else
            notes.changeMarker(markerIndex, nameField.text, noteField.text)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        Label {
            text: qsTr("Flight time %1").arg(Theme.clock(root.timeS))
            color: Theme.textMuted
        }
        TextField {
            id: nameField

            objectName: "markerNameField"
            placeholderText: qsTr("Name")
            maximumLength: 80
            onAccepted: root.accept()
            Layout.fillWidth: true
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 90

            TextArea {
                id: noteField

                objectName: "markerNoteField"
                placeholderText: qsTr("Note")
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                background: Rectangle {
                    color: Theme.background
                    border.color: Theme.border
                }
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "saveMarkerButton"
            text: qsTr("Save")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        Button {
            objectName: "deleteMarkerButton"
            visible: root.markerIndex >= 0
            text: qsTr("Delete")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                root.notes.removeMarker(root.markerIndex)
                root.close()
            }
        }
    }
}
