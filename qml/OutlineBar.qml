// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Shown above the map while the user outlines the site.
Pane {
    id: root

    objectName: "outlineBar"
    property int cornerCount: 0

    signal undoRequested()
    signal finishRequested()
    signal cancelRequested()

    padding: Theme.spacing / 2

    RowLayout {
        spacing: Theme.spacing / 2

        Label {
            text: root.cornerCount < 3 ? qsTr("Click the corners of the site")
                                                 : qsTr("Click the first corner or press Enter to finish")
            Layout.leftMargin: Theme.spacing / 2
            Layout.rightMargin: Theme.spacing / 2
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("Undo")
            enabled: root.cornerCount > 0
            onClicked: root.undoRequested()
        }
        Button {
            objectName: "finishOutlineButton"
            focusPolicy: Qt.TabFocus
            text: qsTr("Done")
            enabled: root.cornerCount > 2
            onClicked: root.finishRequested()
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("Cancel")
            onClicked: root.cancelRequested()
        }
    }
}
