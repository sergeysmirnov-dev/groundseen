// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Warnings of a live flight that the operator has not closed yet.
Rectangle {
    id: root

    required property FlightAlerts alerts
    readonly property int rowHeight: 40

    signal alertSelected(double timeS, var coordinate)

    visible: list.count > 0
    color: Theme.panel
    // More than three would hide the map. The rest can be scrolled.
    implicitHeight: Math.min(list.count, 3) * rowHeight

    ListView {
        id: list

        anchors.fill: parent
        clip: true
        model: root.alerts.alerts

        ScrollBar.vertical: ScrollBar {}

        delegate: Item {
            id: row

            required property int index
            required property eventItem modelData

            width: ListView.view.width
            height: root.rowHeight

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.alertSelected(row.modelData.timeS, row.modelData.coordinate)
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacing
                anchors.rightMargin: Theme.spacing
                spacing: Theme.spacing

                EventIcon {}
                Label {
                    text: Theme.clock(row.modelData.timeS)
                    color: Theme.textMuted
                }
                Label {
                    text: row.modelData.title
                    textFormat: Text.PlainText
                    font.pixelSize: Theme.fontNormal
                    color: Theme.warning
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                }
                Label {
                    text: row.modelData.detail
                    textFormat: Text.PlainText
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Button {
                    objectName: "closeAlertsButton"
                    visible: row.index === 0 && list.count > 1
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Close all")
                    onClicked: root.alerts.closeAll()
                    Layout.preferredHeight: 30
                }
                Button {
                    objectName: "closeAlertButton"
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Close")
                    onClicked: root.alerts.close(row.index)
                    Layout.preferredHeight: 30
                }
            }
        }
    }
}
