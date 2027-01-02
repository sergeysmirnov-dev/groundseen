// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Several hints close together. Opened, it shows the pictures of all of them, so that a verdict for the
// whole group is given with open eyes.
ColumnLayout {
    id: root

    required property HintSearch search
    required property hintGroupItem group
    property bool opened: false
    property int chosen: 0
    property hintItem noHint
    readonly property hintItem best: search.hints[group.best] ?? noHint

    signal clicked()
    signal hintChosen(int number)
    signal verdictGiven(int verdict)

    spacing: 4
    Layout.fillWidth: true

    ItemDelegate {
        id: header

        objectName: "hintGroupHeader"
        text: qsTr("Group of %1, %2").arg(root.group.count).arg(Theme.clock(root.group.timeS))
        leftPadding: 0
        rightPadding: 4
        topPadding: 4
        bottomPadding: 4
        focusPolicy: Qt.TabFocus
        onClicked: root.clicked()
        Layout.fillWidth: true

        background: Rectangle {
            radius: 3
            color: header.hovered || header.visualFocus ? Theme.panelRaised : "transparent"
        }
        contentItem: RowLayout {
            spacing: Theme.spacing

            Image {
                visible: !root.opened
                source: root.best.picture
                smooth: true
                Layout.preferredWidth: 72
                Layout.preferredHeight: 72
            }
            Label {
                text: header.text
                font.pixelSize: Theme.fontNormal
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            FoldArrow {
                open: root.opened
                highlighted: header.hovered
            }
        }
    }
    Flow {
        visible: root.opened
        spacing: 4
        Layout.fillWidth: true

        Repeater {
            objectName: "hintGroupPictures"
            model: root.opened ? root.group.count : 0

            Rectangle {
                id: frame

                required property int index
                readonly property hintItem hint: root.search.hints[root.group.first + index] ?? root.noHint

                width: 44
                height: 44
                color: root.chosen === index ? Theme.accent : "transparent"

                Image {
                    anchors.fill: parent
                    anchors.margins: 2
                    source: frame.hint.picture
                    opacity: frame.hint.verdict === HintSearch.Unchecked ? 1 : 0.4
                    smooth: true
                }
                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: root.hintChosen(frame.index)
                }
            }
        }
    }
    Flow {
        objectName: "groupVerdicts"
        visible: root.opened
        spacing: 4
        Layout.fillWidth: true

        Label {
            text: root.group.uncheckedCount > 0 ? qsTr("All %1:").arg(root.group.uncheckedCount) : qsTr("All:")
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
            height: 28
            verticalAlignment: Text.AlignVCenter
        }
        Repeater {
            model: root.group.uncheckedCount > 0
                   ? [HintSearch.Person, HintSearch.Clue, HintSearch.Mistake] : [HintSearch.Unchecked]

            VerdictButton {
                required property int modelData

                objectName: "groupVerdictButton" + verdict
                verdict: modelData
                onClicked: root.verdictGiven(verdict)
            }
        }
    }
}
