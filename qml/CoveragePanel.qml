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
    readonly property bool videoSizeUsed: coverage.videoSize.width > 0 && !onlyPhotos
    readonly property bool onlyPhotos: coverage.filming === FlightNotes.OnlyPhotos
    readonly property real areaM2: coverage.detailedM2 + coverage.coarseM2 + coverage.missedM2

    signal outlineRequested()
    signal siteRouteRequested()
    signal gapRouteRequested()
    signal addFlightRequested()
    signal gapSelected(int index)
    // The user has pressed Enter in a field or chosen from a list.
    signal editingFinished()

    contentWidth: availableWidth
    // Even an empty bar would take the clicks at the bottom of the panel.
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical: PanelScrollBar {
        parent: root
        x: root.width - width
        height: root.height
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
            border.color: resultRow.swatch === Theme.unwatched ? "white" : resultRow.swatch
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

    Connections {
        target: root.coverage.notes

        // What is set up once is folded when the camera is known. Afterwards the user decides.
        function onReloaded() {
            Qt.callLater(() => cameraGroup.open = !root.confirmed)
        }
    }

    ColumnLayout {
        x: Theme.spacing / 2
        y: Theme.spacing / 2
        width: root.availableWidth - Theme.spacing
        visible: root.flight.loaded
        spacing: Theme.spacing / 2

        PanelGroup {
            id: cameraGroup

            objectName: "cameraGroup"
            title: qsTr("Camera")
            foldable: true
            summary: [directionBox.displayText,
                      root.coverage.fovInLog && root.coverage.fovFromLog
                          ? qsTr("view angle from the log") : qsTr("%1°").arg(Math.round(root.coverage.horizontalFovDeg)),
                      root.coverage.usedSize.width + " x " + root.coverage.usedSize.height].join(" · ")

            PanelHeading {
                text: qsTr("Where it looked")
            }
            PanelBox {
                id: directionBox

                objectName: "directionBox"
                textRole: "text"
                valueRole: "value"
                model: {
                    const choices = [{ text: qsTr("Straight down"), value: FlightNotes.StraightDown }]
                    // Without a heading the tilt is unknown too.
                    if (!root.coverage.headingIsCourse)
                        choices.push({ text: qsTr("Down, tilting with the drone"), value: FlightNotes.FixedDown })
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
            PanelNote {
                visible: !root.confirmed
                text: qsTr("The log has no camera angles. Choose only what you know for sure: "
                           + "the filmed area depends on it.")
            }
            PanelNote {
                objectName: "courseNote"
                visible: root.coverage.headingIsCourse
                text: qsTr("The recording has no heading. The drone is assumed to face the way it flies: if it flew "
                           + "sideways, the frames on the map are turned.")
            }
            PanelHeading {
                text: root.onlyPhotos ? qsTr("Horizontal view angle of a photo, °")
                                      : qsTr("Horizontal view angle in video mode, °")
            }
            CheckBox {
                objectName: "fovFromLogBox"
                visible: root.coverage.fovInLog
                focusPolicy: Qt.TabFocus
                text: qsTr("Take from the log")
                checked: root.coverage.fovFromLog
                onToggled: root.coverage.fovFromLog = checked
            }
            PanelNumber {
                objectName: "fovBox"
                onFinished: root.editingFinished()
                visible: !root.coverage.fovInLog || !root.coverage.fovFromLog
                from: 1
                to: 170
                value: Math.round(root.coverage.horizontalFovDeg)
                onValueModified: root.coverage.horizontalFovDeg = value
            }
            PanelHeading {
                text: root.onlyPhotos ? qsTr("Photo size, pixels") : qsTr("Video size, pixels")
            }
            PanelNote {
                objectName: "videoSizeNote"
                visible: root.videoSizeUsed
                text: qsTr("%1 x %2, from the video").arg(root.coverage.usedSize.width).arg(root.coverage.usedSize.height)
            }
            PanelBox {
                id: sizeBox

                visible: !root.videoSizeUsed

                function applyText(text) {
                    const size = text.match(/^\s*(\d{2,5})\D+(\d{2,5})\s*$/)
                    if (size) {
                        root.coverage.imageWidthPx = Number(size[1])
                        root.coverage.imageHeightPx = Number(size[2])
                    }
                    showSize()
                }

                function showSize() {
                    editText = Qt.binding(() => sizeText)
                }

                readonly property string sizeText: root.coverage.imageWidthPx + " x " + root.coverage.imageHeightPx

                objectName: "sizeBox"
                editable: true
                model: ["8192 x 5460", "6000 x 4000", "5472 x 3648", "4000 x 3000", "3840 x 2160", "2720 x 1530",
                        "1920 x 1080", "1280 x 720", "640 x 512"]
                currentIndex: model.indexOf(sizeText)
                editText: sizeText
                // A ComboBox also puts the text of its current row here by itself, for example when the language changes.
                onEditTextChanged: if (!activeFocus && editText !== sizeText) showSize()
                onActivated: index => {
                    applyText(textAt(index))
                    root.editingFinished()
                }
                onAccepted: {
                    applyText(editText)
                    root.editingFinished()
                }
                onActiveFocusChanged: if (!activeFocus) applyText(editText)
                Layout.fillWidth: true
            }
        }
        PanelGroup {
            title: root.hasSite && root.coverage.available ? qsTr("Survey area, %1").arg(Theme.area(root.areaM2))
                                                                   : qsTr("Survey area")

            PanelNote {
                visible: !root.hasSite
                text: qsTr("The ground that has to be filmed. The percentages and the gaps are counted inside it.")
            }
            RowLayout {
                PanelButton {
                    objectName: "outlineButton"
                    text: root.hasSite ? qsTr("Outline again") : qsTr("Outline the area")
                    onClicked: root.outlineRequested()
                    Layout.fillWidth: true
                }
                PanelButton {
                    objectName: "clearSiteButton"
                    visible: root.hasSite
                    text: qsTr("Clear")
                    onClicked: root.coverage.notes.site = []
                }
            }
            PanelHeading {
                text: qsTr("Required detail, cm per pixel")
            }
            PanelNumber {
                objectName: "detailBox"
                onFinished: root.editingFinished()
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
            PanelNote {
                text: qsTr("For example, 1 cm to find cracks or 5 cm to notice a person.")
            }
        }
        PanelGroup {
            // Not a line of its own: the buttons below must not jump away from the mouse.
            title: root.coverage.busy ? qsTr("Result, calculating…") : qsTr("Result")

            PanelNote {
                visible: !root.confirmed
                text: qsTr("Choose where the camera looked: without it nothing can be counted.")
            }
            PanelHeading {
                visible: filmingBox.visible
                text: qsTr("What counts as filmed")
            }
            PanelBox {
                id: filmingBox

                objectName: "filmingBox"
                visible: model.length > 1
                textRole: "text"
                model: {
                    const choices = [{ text: qsTr("The whole flight, as video"), value: FlightNotes.WholeFlight }]
                    if (root.coverage.videoSpans.length > 0) {
                        choices.unshift({ text: qsTr("Only the video that was watched"), value: FlightNotes.OnlyWatched },
                                        { text: qsTr("Only what is on the added video"), value: FlightNotes.OnlyVideo })
                    }
                    if (root.coverage.photoCount > 0)
                        choices.unshift({ text: qsTr("Only the photos: %1").arg(root.coverage.photoCount),
                                          value: FlightNotes.OnlyPhotos })
                    return choices
                }
                // Read again when the model gets a new number of photos.
                currentIndex: {
                    const filming = root.coverage.filming
                    return model.findIndex(choice => choice.value === filming)
                }
                onActivated: index => {
                    root.coverage.notes.filming = model[index].value
                    root.editingFinished()
                }
                Layout.fillWidth: true
            }
            PanelNote {
                objectName: "wholeFlightNote"
                visible: root.coverage.videoSpans.length > 0 && root.coverage.filming === FlightNotes.WholeFlight
                text: qsTr("The colors and the percentages count the whole flight. The dark zone with a white outline "
                           + "on the map is what the added video shows.")
            }
            PanelNote {
                objectName: "onlyWatchedNote"
                visible: root.coverage.filming === FlightNotes.OnlyWatched
                text: qsTr("The colors show what was played on the screen, not faster than 2x. The dark places inside the "
                           + "white outline were filmed, but nobody has looked at them.")
            }
            PanelHeading {
                visible: (root.coverage.available || notWatchedRow.visible) && !root.hasSite
                text: qsTr("Filmed area")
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
                name: root.coverage.filming === FlightNotes.OnlyWatched ? qsTr("Not filmed or not watched")
                                                                        : qsTr("Never in the frame")
                areaM2: root.coverage.missedM2
            }
            ResultRow {
                id: notWatchedRow

                objectName: "notWatchedRow"
                visible: root.coverage.notWatchedM2 > 0 && !root.hasSite
                swatch: Theme.unwatched
                name: qsTr("Filmed, but not watched")
                areaM2: root.coverage.notWatchedM2
            }
            PanelNote {
                visible: root.coverage.available && !root.hasSite
                text: qsTr("Outline the survey area to see what was missed.")
            }
            PanelNote {
                visible: root.confirmed && root.coverage.withoutPositionS >= 1
                text: qsTr("%1 s without coordinates are not counted.").arg(Math.round(root.coverage.withoutPositionS))
            }
            PanelNote {
                visible: root.confirmed && root.coverage.withoutAngleS >= 1
                text: qsTr("%1 s without a camera angle are not counted.").arg(Math.round(root.coverage.withoutAngleS))
            }
            PanelNote {
                visible: root.confirmed && root.coverage.photosWithoutAngle > 0
                text: qsTr("Photos without a camera angle, not counted: %1.").arg(root.coverage.photosWithoutAngle)
            }
            PanelNote {
                visible: root.coverage.available
                text: root.coverage.filming !== FlightNotes.WholeFlight
                      ? qsTr("Trees, shadows and blur are not known from telemetry.")
                      : qsTr("The camera is considered on for the whole flight. Trees, shadows and blur "
                                             + "are not known from telemetry.")
            }
        }
        PanelGroup {
            visible: root.hasSite
            title: qsTr("Next flight")

            PanelButton {
                objectName: "gapRouteButton"
                enabled: gapView.count > 0
                text: qsTr("Film the gaps…")
                onClicked: root.gapRouteRequested()
                Layout.fillWidth: true
            }
            PanelButton {
                objectName: "siteRouteButton"
                visible: root.hasSite
                text: qsTr("Route over the whole area…")
                onClicked: root.siteRouteRequested()
                Layout.fillWidth: true
            }
            PanelHeading {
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
        }
        PanelGroup {
            title: qsTr("Count together with other flights")

            Repeater {
                objectName: "addedFlightList"
                model: root.coverage.addedFlights

                delegate: RowLayout {
                    id: addedRow

                    required property int index
                    required property addedFlightItem modelData

                    readonly property string problem: {
                        switch (modelData.state) {
                        case AddedFlights.Reading:
                            return qsTr("Reading the log…")
                        case AddedFlights.Unreadable:
                            return qsTr("Cannot be read as a flight log.")
                        case AddedFlights.SameFlight:
                            return qsTr("This flight is counted already.")
                        case AddedFlights.NoCoordinates:
                            return qsTr("The log has no coordinates.")
                        case AddedFlights.NoCameraAngles:
                            return qsTr("The log has no camera angles. Open it and choose where the camera looked.")
                        case AddedFlights.TooFar:
                            return qsTr("Farther than 20 km from this flight.")
                        default:
                            return ""
                        }
                    }

                    ColumnLayout {
                        spacing: 0

                        Label {
                            text: addedRow.modelData.name
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        Label {
                            text: addedRow.problem || addedRow.modelData.startText
                            color: addedRow.problem !== "" && addedRow.modelData.state !== AddedFlights.Reading
                                ? Theme.warning : Theme.textMuted
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }
                    PanelToolButton {
                        objectName: "removeFlightButton"
                        text: "✕"
                        Accessible.name: qsTr("Remove")
                        onClicked: root.coverage.removeFlight(addedRow.index)
                    }
                }
            }
            PanelButton {
                objectName: "addFlightButton"
                text: qsTr("Add another flight…")
                onClicked: root.addFlightRequested()
                Layout.fillWidth: true
            }
            PanelNote {
                visible: root.coverage.addedFlights.length === 0
                text: qsTr("For example, the first flight over the same area, when this one closes its gaps.")
            }
        }
    }
}
