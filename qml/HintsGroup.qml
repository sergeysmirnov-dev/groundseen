// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Places in the video where there may be a person. The program only points at them, the operator decides.
PanelGroup {
    id: root

    required property HintSearch search
    // False for a video without telemetry: there no hint has a place, and the map says so.
    property bool placesKnown: true

    signal hintSelected(int index)
    signal modelRequested()

    title: qsTr("People in the video")
    badge: qsTr("experimental")
    foldable: true
    summary: search.uncheckedCount > 0 ? qsTr("Not checked yet: %1").arg(search.uncheckedCount) : ""

    component VerdictButton: Button {
        id: verdictButton

        required property int verdict

        // All three fit into one line.
        implicitWidth: implicitContentWidth + leftPadding + rightPadding
        implicitHeight: 28
        padding: 7
        focusPolicy: Qt.TabFocus
        font.pixelSize: Theme.fontSmall
    }

    PanelNote {
        text: qsTr("These are only hints. No hint does not mean that nobody is there.")
        color: Theme.text
    }
    PanelNote {
        visible: !root.search.modelFound
        text: qsTr("The search needs a model: RF-DETR Nano as an ONNX file. It works on this computer, "
                   + "the pictures are not sent anywhere.")
    }
    Button {
        objectName: "chooseModelButton"
        visible: !root.search.modelFound
        focusPolicy: Qt.TabFocus
        text: qsTr("Choose the model file…")
        onClicked: root.modelRequested()
    }
    RowLayout {
        visible: root.search.modelFound
        spacing: Theme.spacing

        Button {
            objectName: "searchPeopleButton"
            visible: root.search.running || root.search.progress < 1 || root.search.behindS >= 0
            focusPolicy: Qt.TabFocus
            text: root.search.running ? qsTr("Stop") : root.search.progress > 0 ? qsTr("Go on") : qsTr("Search")
            onClicked: root.search.running ? root.search.stop() : root.search.start()
        }
        Label {
            objectName: "searchState"
            text: root.search.running && root.search.behindS >= 0
                    ? qsTr("Follows the camera, %1 s behind").arg(Math.ceil(root.search.behindS))
                : root.search.running ? qsTr("Searched: %1%").arg(Math.floor(root.search.progress * 100))
                : root.search.behindS >= 0 ? qsTr("Can follow the camera while it films")
                : root.search.progress >= 1 ? qsTr("The whole video has been searched.")
                : root.search.progress > 0 ? qsTr("Stopped at %1%").arg(Math.floor(root.search.progress * 100))
                : qsTr("Looks more often where the picture moves fast")
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
    CheckBox {
        id: thoroughBox

        objectName: "thoroughBox"
        visible: root.search.modelFound
        enabled: !root.search.running
        opacity: enabled ? 1 : 0.5
        focusPolicy: Qt.TabFocus
        text: qsTr("Thoroughly")
        checked: root.search.thorough
        onToggled: root.search.thorough = checked

        HoverHandler {
            id: thoroughHover
        }
        ToolTip.visible: thoroughHover.hovered
        ToolTip.text: qsTr("Looks at every picture in full size too: finds more people, above all small ones,\n"
                           + "but takes about five times as long. What was found before stays.")
    }
    ProgressBar {
        visible: root.search.running && root.search.behindS < 0
        value: root.search.progress
        Layout.fillWidth: true
    }
    PanelNote {
        objectName: "searchError"
        visible: text !== ""
        text: root.search.errorText
        color: Theme.warning
    }
    PanelNote {
        objectName: "tooSmallNote"
        visible: root.search.tooSmallPercent > 0
        text: (root.search.tooSmallPercent > 99
               ? qsTr("The search will hardly find anyone here: the drone flew too high for this camera, "
                      + "and people are too small in the picture.")
               : qsTr("In %1% of the video the drone flew too high for this camera: people are too small there, "
                      + "and the search will hardly find them.").arg(root.search.tooSmallPercent))
              + " " + qsTr("Look through these parts yourself.")
        color: Theme.warning
    }

    ColumnLayout {
        visible: root.search.progress > 0
        spacing: 0

        Label {
            text: qsTr("Show hints from %1%").arg(root.search.leastPercent)
            font.pixelSize: Theme.fontSmall
        }
        Slider {
            id: leastSlider

            objectName: "leastPercentSlider"
            focusPolicy: Qt.TabFocus
            from: root.search.lowestPercent
            to: 90
            stepSize: 5
            snapMode: Slider.SnapAlways
            value: root.search.leastPercent
            onMoved: root.search.leastPercent = value
            Layout.fillWidth: true

            HoverHandler {
                id: sliderHover
            }
            ToolTip.visible: sliderHover.hovered && !leastSlider.pressed
            ToolTip.text: qsTr("How sure the model is. This is not a probability.\nLower: fewer people are missed, "
                               + "more hints are wrong.")
        }
    }

    Repeater {
        id: hintList

        objectName: "hintList"
        // A number, not the list: rows must not be made anew while the search goes on.
        model: root.search.hints.length

        delegate: ItemDelegate {
            id: hintRow

            required property int index
            property hintItem noHint
            readonly property hintItem hint: root.search.hints[index] ?? noHint

            text: qsTr("%1, %2% sure").arg(Theme.clock(hint.timeS)).arg(hint.percent)
            leftPadding: 0
            rightPadding: 0
            topPadding: 4
            bottomPadding: 4
            focusPolicy: Qt.TabFocus
            onClicked: root.hintSelected(index)
            Layout.fillWidth: true

            background: Rectangle {
                radius: 3
                color: hintRow.hovered || hintRow.visualFocus ? Theme.panelRaised : "transparent"
            }
            contentItem: RowLayout {
                spacing: Theme.spacing

                Image {
                    objectName: "hintPicture"
                    source: hintRow.hint.picture
                    smooth: true
                    Layout.preferredWidth: 72
                    Layout.preferredHeight: 72
                }
                ColumnLayout {
                    spacing: 4

                    Label {
                        text: hintRow.text
                        font.pixelSize: Theme.fontNormal
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    Label {
                        visible: text !== ""
                        text: hintRow.hint.verdict === HintSearch.Person ? qsTr("Possibly a person")
                            : hintRow.hint.verdict === HintSearch.Clue ? qsTr("A clue")
                            : hintRow.hint.verdict === HintSearch.Mistake ? qsTr("Nothing here")
                            : hintRow.hint.coordinate.isValid || !root.placesKnown ? ""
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
                            model: hintRow.hint.verdict === HintSearch.Unchecked
                                   ? [HintSearch.Person, HintSearch.Clue, HintSearch.Mistake] : [HintSearch.Unchecked]

                            VerdictButton {
                                required property int modelData

                                verdict: modelData
                                objectName: "verdictButton" + verdict
                                text: verdict === HintSearch.Person ? qsTr("Person")
                                    : verdict === HintSearch.Clue ? qsTr("Clue")
                                    : verdict === HintSearch.Mistake ? qsTr("Nothing")
                                    : qsTr("Take back")
                                // The row disappears, so the click has to end first.
                                onClicked: Qt.callLater(root.search.judge, hintRow.index, verdict)
                            }
                        }
                    }
                }
            }
        }
    }
    PanelNote {
        visible: root.search.progress >= 1 && root.search.behindS < 0 && root.search.uncheckedCount === 0
        text: root.search.checkedCount > 0 ? qsTr("All hints are checked.") : qsTr("Nothing that looks like a person.")
    }
    PanelNote {
        visible: root.search.hints.length < root.search.uncheckedCount
        text: qsTr("Only the surest ones are shown, %1 of %2.").arg(root.search.hints.length).arg(root.search.uncheckedCount)
    }
    CheckBox {
        objectName: "showCheckedBox"
        visible: root.search.checkedCount > 0
        focusPolicy: Qt.TabFocus
        text: qsTr("Show checked ones: %1").arg(root.search.checkedCount)
        checked: root.search.showChecked
        onToggled: root.search.showChecked = checked
    }
}
