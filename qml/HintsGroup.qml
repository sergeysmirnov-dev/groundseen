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

    // The group whose hints are shown one by one, and the one of them that is looked at.
    property string openedGroup
    property int chosen: 0

    PanelNote {
        text: qsTr("These are only hints. No hint does not mean that nobody is there.")
        color: Theme.text
    }
    PanelNote {
        visible: !root.search.modelFound
        text: qsTr("The search needs a model: RF-DETR Nano as an ONNX file. It works on this computer, "
                   + "the pictures are not sent anywhere.")
    }
    PanelButton {
        objectName: "chooseModelButton"
        visible: !root.search.modelFound
        text: qsTr("Choose the model file…")
        onClicked: root.modelRequested()
    }
    RowLayout {
        visible: root.search.modelFound
        spacing: Theme.spacing

        PanelButton {
            objectName: "searchPeopleButton"
            visible: root.search.running || root.search.progress < 1 || root.search.behindS >= 0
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
        objectName: "hintList"
        // A number, not the list: rows must not be made anew while the search goes on.
        model: root.search.groups.length

        delegate: ColumnLayout {
            id: groupRow

            required property int index
            property hintGroupItem noGroup
            property hintItem noHint
            readonly property hintGroupItem group: root.search.groups[index] ?? noGroup
            readonly property bool many: group.count > 1
            readonly property bool opened: many && root.openedGroup === group.id
            readonly property int chosen: Math.min(root.chosen, group.count - 1)
            readonly property int hintIndex: group.first + (opened ? chosen : 0)

            spacing: 4

            HintGroupRow {
                objectName: "hintGroupRow"
                visible: groupRow.many
                search: root.search
                group: groupRow.group
                opened: groupRow.opened
                chosen: groupRow.chosen
                onClicked: {
                    root.openedGroup = groupRow.opened ? "" : groupRow.group.id
                    root.chosen = groupRow.group.best - groupRow.group.first
                    if (groupRow.opened)
                        root.hintSelected(groupRow.group.best)
                }
                onHintChosen: number => {
                    root.chosen = number
                    root.hintSelected(groupRow.group.first + number)
                }
                onVerdictGiven: verdict => Qt.callLater(root.search.judgeGroup, groupRow.index, verdict)
            }
            HintRow {
                objectName: "hintRow"
                visible: !groupRow.many || groupRow.opened
                hint: root.search.hints[groupRow.hintIndex] ?? groupRow.noHint
                placesKnown: root.placesKnown
                onClicked: root.hintSelected(groupRow.hintIndex)
                onVerdictGiven: verdict => Qt.callLater(root.search.judge, groupRow.hintIndex, verdict)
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
