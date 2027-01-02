// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Says in time that the disk will be full. Closed, it comes back only when it gets worse.
Rectangle {
    id: root

    required property RecordingSpace space
    property int closedState: RecordingSpace.Enough

    visible: space.watching && space.state > closedState
    color: Theme.panel
    implicitHeight: 40

    Connections {
        target: root.space

        function onWatchingChanged() {
            root.closedState = RecordingSpace.Enough
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacing
        anchors.rightMargin: Theme.spacing
        spacing: Theme.spacing

        EventIcon {}
        Label {
            objectName: "diskText"
            text: root.space.state === RecordingSpace.Full
                    ? qsTr("The disk is almost full: the video is not recorded, only the flight.")
                : root.space.minutesLeft >= 0
                    ? qsTr("The disk has room for %1 min of video.").arg(root.space.minutesLeft)
                : qsTr("Little room on the disk: %1 GB.").arg(Theme.number(root.space.freeGb, 1))
            color: Theme.warning
            font.pixelSize: Theme.fontNormal
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        PanelButton {
            text: qsTr("Open the folder")
            onClicked: Qt.openUrlExternally(root.space.folderUrl)
            Layout.preferredHeight: 30
        }
        PanelButton {
            objectName: "closeDiskButton"
            text: qsTr("Close")
            onClicked: root.closedState = root.space.state
            Layout.preferredHeight: 30
        }
    }
}
