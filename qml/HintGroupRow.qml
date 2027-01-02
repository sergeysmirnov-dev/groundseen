// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Several hints close together. Opened, it is a block of its own: the chosen hint, what the operator
// says about it, the pictures of all of them, and at the end one verdict for the whole group. It is
// given with open eyes, because the pictures are above it.
Rectangle {
    id: root

    required property HintSearch search
    required property hintGroupItem group
    property bool placesKnown: true
    readonly property bool opened: search.openedGroup === group.number
    readonly property hintItem chosen: search.chosenHint
    readonly property int margin: opened ? 8 : 0

    signal hintSelected(int number)

    color: opened ? Theme.background : "transparent"
    border.color: Theme.accent
    border.width: opened ? 1 : 0
    radius: 6
    implicitHeight: column.implicitHeight + 2 * margin
    Layout.fillWidth: true

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: root.margin
        spacing: 6

        ItemDelegate {
            id: header

            objectName: "hintGroupHeader"
            text: qsTr("Group of %1, %2").arg(root.group.count).arg(Theme.clock(root.group.timeS))
            leftPadding: 0
            rightPadding: 4
            topPadding: 4
            bottomPadding: 4
            focusPolicy: Qt.TabFocus
            onClicked: {
                root.search.openedGroup = root.opened ? -1 : root.group.number
                if (root.opened)
                    root.hintSelected(root.chosen.number)
            }
            Layout.fillWidth: true

            background: Rectangle {
                radius: 3
                color: header.hovered || header.visualFocus ? Theme.panelRaised : "transparent"
            }
            contentItem: RowLayout {
                spacing: Theme.spacing

                Image {
                    visible: !root.opened
                    source: root.group.best.picture
                    smooth: true
                    Layout.preferredWidth: 72
                    Layout.preferredHeight: 72
                }
                Label {
                    text: header.text
                    font.pixelSize: Theme.fontNormal
                    font.bold: root.opened
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                FoldArrow {
                    open: root.opened
                    highlighted: header.hovered
                }
            }
        }

        Loader {
            active: root.opened
            visible: active
            Layout.fillWidth: true

            sourceComponent: ColumnLayout {
                spacing: 6

                HintView {
                    objectName: "chosenHint"
                    hint: root.chosen
                    placesKnown: root.placesKnown
                    onClicked: root.hintSelected(root.chosen.number)
                }
                VerdictRow {
                    checked: root.chosen.verdict !== HintSearch.Unchecked
                    onVerdictGiven: verdict => Qt.callLater(root.search.judge, root.chosen.number, verdict)
                }
                PanelNote {
                    text: qsTr("Choose an object to look at:")
                    Layout.topMargin: 4
                }
                Flow {
                    spacing: 4
                    Layout.fillWidth: true

                    Repeater {
                        objectName: "hintGroupPictures"
                        model: root.search.openedHints

                        Rectangle {
                            id: frame

                            required property hintItem hint

                            width: 44
                            height: 44
                            color: root.chosen.number === hint.number ? Theme.accent : "transparent"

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
                                onTapped: root.hintSelected(frame.hint.number)
                            }
                        }
                    }
                }
                Rectangle {
                    color: Theme.border
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    Layout.topMargin: 4
                }
                PanelNote {
                    text: root.group.uncheckedCount > 0
                          ? qsTr("Give the whole group one label, objects: %1").arg(root.group.uncheckedCount)
                          : qsTr("The whole group is checked.")
                }
                VerdictRow {
                    checked: root.group.uncheckedCount === 0
                    buttonName: "groupVerdictButton"
                    onVerdictGiven: verdict => Qt.callLater(root.search.judgeGroup, root.group.number, verdict)
                }
            }
        }
    }
}
