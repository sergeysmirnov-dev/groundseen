// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// How well a place on the map was filmed, and all the moments when it was in the frame.
OverlayPane {
    id: root

    required property CoverageCheck coverage
    property real maximumHeight: 400

    readonly property placeItem place: coverage.place
    readonly property bool filmed: place.moments.length > 0

    // A live drone can be sent to this place.
    property bool canFly: false
    property bool canAim: false

    signal flyRequested()
    signal watchRequested()
    signal momentSelected(real timeS)
    signal markerRequested()

    width: 260
    height: Math.min(implicitHeight, maximumHeight)

    component Fact: ColumnLayout {
        id: fact

        required property string name
        required property string value

        spacing: 0
        Layout.fillWidth: true
        Layout.preferredWidth: 1

        Label {
            text: fact.value
            font.pixelSize: Theme.fontLarge
        }
        Label {
            text: fact.name
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        RowLayout {
            Label {
                text: qsTr("%1, %2").arg(root.place.coordinate.latitude.toFixed(5))
                                    .arg(root.place.coordinate.longitude.toFixed(5))
                color: Theme.textMuted
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            ToolButton {
                objectName: "closePlaceButton"
                focusPolicy: Qt.TabFocus
                text: "✕"
                Accessible.name: qsTr("Close")
                onClicked: root.coverage.clearPlace()
            }
        }

        Label {
            objectName: "placeText"
            visible: !root.filmed
            text: root.coverage.cameraDirection === FlightNotes.NotConfirmed
                ? qsTr("Open the Coverage tab and confirm where the camera looked.")
                : qsTr("This place was never in the frame.")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Button {
            objectName: "addMarkerButton"
            focusPolicy: Qt.TabFocus
            text: qsTr("Add a marker…")
            onClicked: root.markerRequested()
            Layout.fillWidth: true
        }

        Button {
            objectName: "flyButton"
            visible: root.canFly
            focusPolicy: Qt.TabFocus
            text: qsTr("Fly here…")
            onClicked: root.flyRequested()
            Layout.fillWidth: true
        }

        Button {
            objectName: "watchButton"
            visible: root.canAim
            focusPolicy: Qt.TabFocus
            text: qsTr("Keep the camera here")
            onClicked: root.watchRequested()
            Layout.fillWidth: true
        }

        // Three separate numbers on purpose: one score would hide why a place is bad.
        RowLayout {
            visible: root.filmed
            spacing: Theme.spacing

            Fact {
                objectName: "detailFact"
                name: qsTr("cm per pixel")
                value: root.filmed ? Theme.number(root.place.moments[0].cmPerPixel, 1) : ""
            }
            Fact {
                name: qsTr("from vertical")
                value: root.filmed ? Math.round(root.place.moments[0].angleDeg) + "°" : ""
            }
            Fact {
                objectName: "directionsFact"
                name: qsTr("directions")
                value: qsTr("%1 of 9").arg(root.place.directionCount)
                HoverHandler {
                    id: directionsHover
                }
                ToolTip.visible: directionsHover.hovered
                ToolTip.text: qsTr("Eight sides and from above, only with the required detail")
            }
        }

        Label {
            visible: root.filmed
            objectName: "momentHeading"
            text: root.place.onlyPhotos
                ? qsTr("On photos: %1, best detail first").arg(root.place.moments.length)
                : qsTr("In the frame, best detail first")
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }

        ListView {
            id: momentList

            objectName: "momentList"
            visible: root.filmed
            clip: true
            model: root.place.moments
            implicitHeight: contentHeight
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollBar.vertical: ScrollBar {}

            delegate: ItemDelegate {
                id: row

                required property momentItem modelData
                // The cursor moves only through the open flight.
                readonly property bool fromOpenFlight: modelData.flightName === ""

                width: ListView.view.width
                padding: Theme.spacing / 2
                focusPolicy: fromOpenFlight ? Qt.TabFocus : Qt.NoFocus
                onClicked: {
                    if (fromOpenFlight)
                        root.momentSelected(modelData.onVideo ? modelData.videoS : modelData.bestS)
                }
                ToolTip.visible: hovered && (!fromOpenFlight || modelData.onVideo)
                ToolTip.text: !fromOpenFlight
                    ? qsTr("From %1. Open this log to see the moment.").arg(modelData.flightName)
                    : modelData.videoS === modelData.bestS ? qsTr("Click to see it on the video")
                    : qsTr("Only a part of it is on the video. Click to see it at %1.").arg(Theme.clock(modelData.videoS))

                background: Rectangle {
                    color: row.fromOpenFlight && (row.hovered || row.visualFocus) ? Theme.panelRaised : "transparent"
                }
                contentItem: RowLayout {
                    spacing: Theme.spacing

                    Rectangle {
                        implicitWidth: 10
                        implicitHeight: 10
                        radius: 2
                        color: row.modelData.detailed ? root.coverage.detailedColor : root.coverage.coarseColor
                    }
                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        RowLayout {
                            spacing: Theme.spacing / 2

                            Label {
                                text: Theme.clock(row.modelData.bestS)
                            }
                            Rectangle {
                                objectName: "onVideoMark"
                                visible: row.modelData.onVideo
                                implicitWidth: onVideoText.implicitWidth + 8
                                implicitHeight: onVideoText.implicitHeight + 2
                                radius: 3
                                color: Theme.film

                                Label {
                                    id: onVideoText

                                    anchors.centerIn: parent
                                    text: qsTr("video")
                                    color: Theme.filmText
                                    font.pixelSize: Theme.fontSmall
                                }
                            }
                        }
                        Label {
                            visible: !row.fromOpenFlight
                            text: row.modelData.flightName
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                    }
                    Label {
                        text: qsTr("%1 cm").arg(Theme.number(row.modelData.cmPerPixel, 1))
                    }
                    Label {
                        text: Math.round(row.modelData.angleDeg) + "°"
                        color: Theme.textMuted
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: 28
                    }
                }
            }
        }
    }
}
