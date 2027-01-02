// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One task of a side panel on its own background: a title and everything that belongs to it.
Rectangle {
    id: root

    property string title
    // A short remark next to the title.
    property string badge
    // A group that is needed once can be folded. Then the summary says what is inside.
    property bool foldable: false
    property bool open: true
    property string summary
    default property alias content: body.data

    color: Theme.panel
    radius: 6
    implicitHeight: column.implicitHeight + 2 * Theme.spacing
    Layout.fillWidth: true

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: Theme.spacing
        spacing: Theme.spacing / 2

        AbstractButton {
            id: header

            objectName: "foldButton"
            enabled: root.foldable
            focusPolicy: root.foldable ? Qt.TabFocus : Qt.NoFocus
            text: root.title
            onClicked: root.open = !root.open
            Layout.fillWidth: true

            contentItem: RowLayout {
                Label {
                    text: header.text
                    font.pixelSize: Theme.fontNormal
                    font.bold: true
                    font.underline: header.visualFocus
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label {
                    objectName: "badge"
                    visible: text !== ""
                    leftPadding: 6
                    rightPadding: 6
                    text: root.badge
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontSmall
                    background: Rectangle {
                        radius: 3
                        color: "transparent"
                        border.color: Theme.border
                    }
                }
                FoldArrow {
                    visible: root.foldable
                    open: root.open
                    highlighted: header.hovered
                }
            }
        }
        PanelNote {
            visible: !root.open && text !== ""
            text: root.summary
        }
        ColumnLayout {
            id: body

            visible: root.open
            spacing: Theme.spacing / 2
        }
    }
}
