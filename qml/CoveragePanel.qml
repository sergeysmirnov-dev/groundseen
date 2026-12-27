// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Camera, required detail and site on one side, what was filmed and what was missed on the other.
ScrollView {
    id: root

    required property FlightReplay flight
    required property CoverageCheck coverage

    readonly property bool hasSite: coverage.notes.site.length > 0
    readonly property bool confirmed: coverage.cameraDirection !== FlightNotes.NotConfirmed
    readonly property real areaM2: coverage.detailedM2 + coverage.coarseM2 + coverage.missedM2

    signal outlineRequested()
    signal gapSelected(int index)
    // The user has pressed Enter in a field or chosen from a list.
    signal editingFinished()

    contentWidth: availableWidth
    // Even an empty bar would take the clicks at the bottom of the panel.
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component Heading: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
        elide: Text.ElideRight
        Layout.fillWidth: true
        Layout.topMargin: Theme.spacing / 2
    }

    component NumberField: SpinBox {
        editable: true
        Keys.onReturnPressed: root.editingFinished()
        Keys.onEnterPressed: root.editingFinished()
        Layout.fillWidth: true
    }

    component Note: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    component ResultRow: RowLayout {
        id: resultRow

        required property color swatch
        required property string name
        required property real areaM2

        spacing: Theme.spacing / 2

        Rectangle {
            implicitWidth: 12
            implicitHeight: 12
            radius: 2
            color: resultRow.swatch
        }
        Label {
            text: resultRow.name
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Label {
            text: root.hasSite ? qsTr("%1%").arg(Math.round(100 * resultRow.areaM2 / Math.max(root.areaM2, 1)))
                               : Theme.area(resultRow.areaM2)
        }
    }

    ColumnLayout {
        x: Theme.spacing
        width: root.availableWidth - 2 * Theme.spacing
        visible: root.flight.loaded
        spacing: Theme.spacing / 2

        Heading {
            text: qsTr("The camera looked")
        }
        ComboBox {
            id: directionBox

            objectName: "directionBox"
            textRole: "text"
            valueRole: "value"
            model: {
                const choices = [
                    { text: qsTr("Straight down"), value: FlightNotes.StraightDown },
                    { text: qsTr("Down, tilting with the drone"), value: FlightNotes.FixedDown },
                ]
                if (root.coverage.anglesInLog)
                    choices.unshift({ text: qsTr("As recorded in the log"), value: FlightNotes.FromLog })
                return choices
            }
            displayText: currentIndex < 0 ? qsTr("Choose…") : currentText
            // Read again when the list of choices changes together with the flight.
            currentIndex: {
                const direction = root.coverage.cameraDirection
                return model.findIndex(choice => choice.value === direction)
            }
            onActivated: index => {
                root.coverage.notes.cameraDirection = model[index].value
                root.editingFinished()
            }
            Layout.fillWidth: true
        }
        Note {
            visible: !root.confirmed
            text: qsTr("The log has no camera angles. Choose only what you know for sure: "
                       + "the filmed area depends on it.")
        }

        Heading {
            text: qsTr("Horizontal view angle in video mode, °")
        }
        CheckBox {
            objectName: "fovFromLogBox"
            visible: root.coverage.fovInLog
            focusPolicy: Qt.TabFocus
            text: qsTr("Take from the log")
            checked: root.coverage.fovFromLog
            onToggled: root.coverage.fovFromLog = checked
        }
        NumberField {
            objectName: "fovBox"
            visible: !root.coverage.fovInLog || !root.coverage.fovFromLog
            from: 1
            to: 170
            value: Math.round(root.coverage.horizontalFovDeg)
            onValueModified: root.coverage.horizontalFovDeg = value
        }

        Heading {
            text: qsTr("Video size, pixels")
        }
        ComboBox {
            id: sizeBox

            function applyText() {
                const size = editText.match(/^\s*(\d{2,5})\D+(\d{2,5})\s*$/)
                if (size) {
                    root.coverage.imageWidthPx = Number(size[1])
                    root.coverage.imageHeightPx = Number(size[2])
                }
                editText = Qt.binding(() => sizeText)
            }

            readonly property string sizeText: root.coverage.imageWidthPx + " x " + root.coverage.imageHeightPx

            objectName: "sizeBox"
            editable: true
            model: ["3840 x 2160", "2720 x 1530", "1920 x 1080", "1280 x 720", "640 x 512"]
            editText: sizeText
            onActivated: index => {
                editText = textAt(index)
                applyText()
                root.editingFinished()
            }
            onAccepted: {
                applyText()
                root.editingFinished()
            }
            onActiveFocusChanged: if (!activeFocus) applyText()
            Layout.fillWidth: true
        }

        Heading {
            text: qsTr("Required detail, cm per pixel")
        }
        NumberField {
            objectName: "detailBox"
            // Tenths of a centimetre: the box works with whole numbers.
            from: 1
            to: 1000
            stepSize: value < 20 ? 1 : 5
            value: Math.round(root.coverage.requiredCmPerPixel * 10)
            // Nothing but a new locale makes the box write its text again after a change of language.
            locale: Qt.locale(Theme.decimalMark === "," ? "ru" : "en")
            textFromValue: value => Theme.number(value / 10, 1)
            valueFromText: text => Math.round(Number(text.replace(",", ".")) * 10)
            validator: RegularExpressionValidator {
                regularExpression: /\d{1,3}([.,]\d?)?/
            }
            onValueModified: root.coverage.requiredCmPerPixel = value / 10
        }
        Note {
            text: qsTr("For example, 1 cm to find cracks or 5 cm to notice a person.")
        }

        RowLayout {
            Layout.topMargin: Theme.spacing / 2

            Button {
                objectName: "outlineButton"
                focusPolicy: Qt.TabFocus
                text: root.hasSite ? qsTr("Outline again") : qsTr("Outline the site")
                onClicked: root.outlineRequested()
                Layout.fillWidth: true
            }
            Button {
                objectName: "clearSiteButton"
                focusPolicy: Qt.TabFocus
                visible: root.hasSite
                text: qsTr("Clear")
                onClicked: root.coverage.notes.site = []
            }
        }

        Note {
            visible: root.coverage.busy
            text: qsTr("Calculating…")
        }
        Heading {
            visible: root.coverage.available
            text: root.hasSite ? qsTr("Site, %1").arg(Theme.area(root.areaM2)) : qsTr("Filmed area")
        }
        Rectangle {
            visible: root.coverage.available && root.hasSite
            color: root.coverage.missedColor
            implicitHeight: 10
            Layout.fillWidth: true

            Rectangle {
                height: parent.height
                width: parent.width * (root.coverage.detailedM2 + root.coverage.coarseM2) / Math.max(root.areaM2, 1)
                color: root.coverage.coarseColor
            }
            Rectangle {
                height: parent.height
                width: parent.width * root.coverage.detailedM2 / Math.max(root.areaM2, 1)
                color: root.coverage.detailedColor
            }
        }
        ResultRow {
            objectName: "detailedRow"
            visible: root.coverage.available
            swatch: root.coverage.detailedColor
            name: qsTr("Filmed with this detail")
            areaM2: root.coverage.detailedM2
        }
        ResultRow {
            visible: root.coverage.available
            swatch: root.coverage.coarseColor
            name: qsTr("Filmed with less detail")
            areaM2: root.coverage.coarseM2
        }
        ResultRow {
            visible: root.coverage.available && root.hasSite
            swatch: root.coverage.missedColor
            name: qsTr("Never in the frame")
            areaM2: root.coverage.missedM2
        }
        Note {
            visible: root.coverage.available && !root.hasSite
            text: qsTr("Outline the site to see what was missed.")
        }

        Heading {
            visible: gapView.count > 0
            text: qsTr("Gaps, the largest first")
        }
        Repeater {
            id: gapView

            objectName: "gapList"
            // The rest is on the map: a long list of tiny gaps helps nobody.
            model: root.coverage.gaps.slice(0, 10)

            delegate: ItemDelegate {
                id: gapRow

                required property int index
                required property gapItem modelData

                padding: Theme.spacing / 2
                leftPadding: 0
                rightPadding: 0
                focusPolicy: Qt.TabFocus
                onClicked: root.gapSelected(index)
                Layout.fillWidth: true

                background: Rectangle {
                    color: gapRow.hovered || gapRow.visualFocus ? Theme.panelRaised : "transparent"
                }
                contentItem: RowLayout {
                    Label {
                        text: qsTr("Gap %1").arg(gapRow.index + 1)
                        Layout.fillWidth: true
                    }
                    Label {
                        text: Theme.area(gapRow.modelData.areaM2)
                    }
                }
            }
        }

        Note {
            visible: root.confirmed && root.coverage.withoutPositionS >= 1
            text: qsTr("%1 s without coordinates are not counted.").arg(Math.round(root.coverage.withoutPositionS))
        }
        Note {
            visible: root.confirmed && root.coverage.withoutAngleS >= 1
            text: qsTr("%1 s without a camera angle are not counted.").arg(Math.round(root.coverage.withoutAngleS))
        }
        Note {
            visible: root.coverage.available
            text: qsTr("The camera is considered on for the whole flight. Trees, shadows and blur are not known "
                       + "from telemetry.")
            Layout.bottomMargin: Theme.spacing
        }
    }
}
