// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Shown above the map while the user draws an area or a line.
OverlayPane {
    id: root

    objectName: "outlineBar"
    property int cornerCount: 0
    // A line has two points or more, an area three corners.
    property bool closed: true
    // The first point of a line makes an area.
    property bool mayClose: false
    // Only one place is wanted.
    property bool single: false
    // Of a line, for measuring.
    property real lengthM: 0
    readonly property bool complete: cornerCount >= (closed ? 3 : 2)

    signal undoRequested()
    signal finishRequested()
    signal cancelRequested()

    padding: Theme.spacing / 2

    RowLayout {
        spacing: Theme.spacing / 2

        Label {
            text: root.single ? qsTr("Click the place")
                : root.closed ? (root.complete ? qsTr("Click the first corner or press Enter to finish")
                                               : qsTr("Click the corners of the area"))
                              : root.mayClose && root.cornerCount > 2
                                    ? qsTr("Enter finishes the line, the first point makes an area")
                              : (root.complete ? qsTr("Click the next point or press Enter to finish")
                                               : qsTr("Click the points one after another"))
            Layout.leftMargin: Theme.spacing / 2
            Layout.rightMargin: Theme.spacing / 2
        }
        Label {
            objectName: "drawnLength"
            visible: !root.closed && root.complete
            text: Theme.distance(root.lengthM)
            font.bold: true
            Layout.rightMargin: Theme.spacing / 2
        }
        Button {
            focusPolicy: Qt.TabFocus
            visible: !root.single
            text: qsTr("Undo")
            enabled: root.cornerCount > 0
            onClicked: root.undoRequested()
        }
        Button {
            objectName: "finishOutlineButton"
            focusPolicy: Qt.TabFocus
            visible: !root.single
            text: qsTr("Done")
            enabled: root.complete
            onClicked: root.finishRequested()
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("Cancel")
            onClicked: root.cancelRequested()
        }
    }
}
