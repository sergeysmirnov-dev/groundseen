// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// One place where there may be a person: its picture and what the operator can say about it.
ItemDelegate {
    id: root

    required property hintItem hint
    property bool placesKnown: true

    // The row may disappear then, so the click has to end first.
    signal verdictGiven(int verdict)

    text: qsTr("%1, %2% sure").arg(Theme.clock(hint.timeS)).arg(hint.percent)
    leftPadding: 0
    rightPadding: 0
    topPadding: 4
    bottomPadding: 4
    focusPolicy: Qt.TabFocus
    Layout.fillWidth: true

    background: Rectangle {
        radius: 3
        color: root.hovered || root.visualFocus ? Theme.panelRaised : "transparent"
    }
    contentItem: RowLayout {
        spacing: Theme.spacing

        Image {
            objectName: "hintPicture"
            source: root.hint.picture
            smooth: true
            Layout.preferredWidth: 72
            Layout.preferredHeight: 72
        }
        ColumnLayout {
            spacing: 4

            Label {
                text: root.text
                font.pixelSize: Theme.fontNormal
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Label {
                visible: text !== ""
                text: root.hint.verdict === HintSearch.Person ? qsTr("Possibly a person")
                    : root.hint.verdict === HintSearch.Clue ? qsTr("A clue")
                    : root.hint.verdict === HintSearch.Mistake ? qsTr("Nothing here")
                    : root.hint.coordinate.isValid || !root.placesKnown ? ""
                    : qsTr("Not on the map: the direction of the camera is unknown")
                color: Theme.textMuted
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Flow {
                spacing: 4
                Layout.fillWidth: true

                Repeater {
                    model: root.hint.verdict === HintSearch.Unchecked
                           ? [HintSearch.Person, HintSearch.Clue, HintSearch.Mistake] : [HintSearch.Unchecked]

                    VerdictButton {
                        required property int modelData

                        verdict: modelData
                        onClicked: root.verdictGiven(verdict)
                    }
                }
            }
        }
    }
}
