// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia
import GroundSeen.Models
import GroundSeen.Video

// The picture that the camera saw at the time cursor.
Rectangle {
    id: root

    required property FlightReplay flight
    required property FlightVideo video
    required property CoverageCheck coverage
    required property HintSearch search
    readonly property VideoPlayer player: video.player
    readonly property bool showsPicture: player.loaded && video.atCursor

    signal closeRequested()
    signal addVideoRequested()
    signal savePictureRequested()
    signal saveSeriesRequested()
    signal searchRequested()
    signal editingFinished()

    color: Theme.panel

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacing
        spacing: Theme.spacing / 2

        RowLayout {
            ComboBox {
                objectName: "videoBox"
                visible: root.video.names.length > 1
                focusPolicy: Qt.TabFocus
                model: root.video.names
                currentIndex: root.video.currentIndex
                onActivated: index => {
                    root.video.currentIndex = index
                    root.editingFinished()
                }
                Layout.fillWidth: true
            }
            Label {
                objectName: "videoName"
                visible: root.video.names.length < 2
                text: root.video.name
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
            ToolButton {
                objectName: "closeVideoButton"
                focusPolicy: Qt.TabFocus
                text: "✕"
                Accessible.name: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }

        Rectangle {
            id: screen

            color: "black"
            Layout.fillWidth: true
            Layout.fillHeight: true

            VideoOutput {
                id: output

                objectName: "videoOutput"
                anchors.fill: parent
                visible: root.showsPicture
                Component.onCompleted: root.player.videoSink = videoSink
            }

            // The selected place. Outside the picture there is nothing to mark.
            Item {
                objectName: "placeMark"
                visible: root.showsPicture && root.coverage.placeInPicture
                x: output.contentRect.x + root.coverage.picturePlace.x * output.contentRect.width
                y: output.contentRect.y + root.coverage.picturePlace.y * output.contentRect.height

                Rectangle {
                    anchors.centerIn: parent
                    width: 22
                    height: 22
                    radius: 11
                    color: "transparent"
                    border.width: 4
                    border.color: "black"
                    opacity: 0.6
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    radius: 10
                    color: "transparent"
                    border.width: 2
                    border.color: "white"
                }
            }

            Repeater {
                objectName: "hintMarks"
                model: root.search.marks

                Rectangle {
                    id: hintMark

                    required property hintMarkItem modelData

                    // A little larger than the finding, which has to stay visible.
                    x: output.contentRect.x + modelData.box.x * output.contentRect.width - 4
                    y: output.contentRect.y + modelData.box.y * output.contentRect.height - 4
                    width: modelData.box.width * output.contentRect.width + 8
                    height: modelData.box.height * output.contentRect.height + 8
                    visible: root.showsPicture
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.hint

                    Label {
                        anchors.bottom: parent.top
                        leftPadding: 3
                        rightPadding: 3
                        text: qsTr("%1%").arg(hintMark.modelData.percent)
                        color: Theme.background
                        font.pixelSize: Theme.fontSmall
                        background: Rectangle {
                            color: Theme.hint
                        }
                    }
                }
            }

            MouseArea {
                objectName: "pictureArea"
                x: output.contentRect.x
                y: output.contentRect.y
                width: output.contentRect.width
                height: output.contentRect.height
                visible: root.showsPicture
                cursorShape: Qt.CrossCursor
                onClicked: mouse => {
                    root.editingFinished()
                    const place = root.coverage.coordinateAt(Qt.point(mouse.x / width, mouse.y / height))
                    if (place.isValid)
                        root.coverage.selectPlace(place)
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.spacing
                visible: !root.showsPicture
                spacing: Theme.spacing

                Label {
                    objectName: "videoStatus"
                    text: root.video.reading ? qsTr("Reading the video, %1%").arg(Math.floor(root.video.progress * 100))
                        : root.video.errorText !== "" ? root.video.errorText
                        : qsTr("The video has no picture for this moment. It covers %1 – %2.")
                              .arg(root.clock(root.video.startS)).arg(root.clock(root.video.endS))
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Button {
                    objectName: "goToVideoButton"
                    visible: root.player.loaded && root.video.startS < root.flight.durationS && root.video.endS > 0
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Go to the video")
                    onClicked: root.flight.seek(root.video.startS)
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }

        PanelNote {
            objectName: "alignmentNote"
            visible: root.player.loaded
            text: {
                switch (root.video.alignment) {
                case FlightVideo.FromTelemetry:
                    return qsTr("Lined up with the flight by the telemetry of the video.")
                case FlightVideo.FromFile:
                    return qsTr("Lined up by the time in the file. Cameras are often wrong by seconds: "
                                + "compare a turn or the takeoff and correct the start.")
                case FlightVideo.ByHand:
                    return qsTr("The start was set by hand.")
                default:
                    return qsTr("The file does not say when it was filmed. Set the start: "
                                + "compare a turn or the takeoff with the map.")
                }
            }
        }
        RowLayout {
            visible: root.player.loaded
            spacing: Theme.spacing

            Label {
                text: qsTr("Start of the video, s")
            }
            PanelNumber {
                objectName: "videoStartBox"
                onFinished: root.editingFinished()
                // Tenths of a second. Later than this nobody films one flight.
                from: -864000
                to: 864000
                value: Math.round(root.video.startS * 10)
                locale: Qt.locale(Theme.decimalMark === "," ? "ru" : "en")
                textFromValue: value => Theme.number(value / 10, 1)
                valueFromText: text => Math.round(Number(text.replace(",", ".")) * 10)
                validator: RegularExpressionValidator {
                    regularExpression: /-?\d{1,5}([.,]\d?)?/
                }
                onValueModified: root.video.startS = value / 10
                Layout.maximumWidth: 150
            }
            Button {
                objectName: "alignAgainButton"
                visible: root.video.alignment === FlightVideo.ByHand
                focusPolicy: Qt.TabFocus
                text: qsTr("Reset")
                onClicked: root.video.alignAgain()
            }
        }
        Flow {
            spacing: Theme.spacing / 2
            Layout.fillWidth: true

            Button {
                objectName: "savePictureButton"
                visible: root.player.loaded
                enabled: root.showsPicture
                opacity: enabled ? 1 : 0.5
                focusPolicy: Qt.TabFocus
                text: qsTr("Save picture…")
                onClicked: root.savePictureRequested()
            }
            Button {
                objectName: "saveSeriesButton"
                visible: root.player.loaded
                focusPolicy: Qt.TabFocus
                text: qsTr("Pictures for a map…")
                onClicked: root.saveSeriesRequested()
            }
            Button {
                objectName: "peopleButton"
                visible: root.player.loaded && root.search.available
                focusPolicy: Qt.TabFocus
                text: qsTr("Search for people…")
                onClicked: root.searchRequested()
            }
            Button {
                focusPolicy: Qt.TabFocus
                text: qsTr("Add video…")
                onClicked: root.addVideoRequested()
            }
            Button {
                objectName: "removeVideoButton"
                visible: !root.video.own
                focusPolicy: Qt.TabFocus
                text: qsTr("Remove")
                onClicked: root.video.close()
            }
        }
    }

    function clock(seconds: real): string {
        return (seconds < 0 ? "−" : "") + Theme.clock(Math.abs(seconds))
    }
}
