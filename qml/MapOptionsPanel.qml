// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Layers, track color and background of the map. Changes apply at once.
Popup {
    id: root

    required property MapOptions options
    property bool hasVideo: false

    signal serverRequested()
    signal elevationRequested()

    padding: Theme.spacing
    margins: 4 // stays inside a small window
    contentWidth: 270
    // The button that opens the panel also closes it.
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

    component Heading: Label {
        color: Theme.textMuted
        font.pixelSize: Theme.fontSmall
    }

    component Layer: CheckBox {
        focusPolicy: Qt.TabFocus
        padding: 2
    }

    component Level: Slider {
        focusPolicy: Qt.TabFocus
        from: -0.8
        to: 0.8
        padding: 2
        Layout.fillWidth: true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing / 2

        Heading {
            text: qsTr("Show on the map")
        }
        GridLayout {
            columns: 2
            rowSpacing: 0

            Layer {
                objectName: "trackLayerBox"
                text: qsTr("Track")
                checked: root.options.trackVisible
                onToggled: root.options.trackVisible = checked
            }
            Layer {
                text: qsTr("Events")
                checked: root.options.eventsVisible
                onToggled: root.options.eventsVisible = checked
            }
            Layer {
                text: qsTr("Markers")
                checked: root.options.markersVisible
                onToggled: root.options.markersVisible = checked
            }
            Layer {
                objectName: "coverageLayerBox"
                text: qsTr("Survey area and coverage")
                checked: root.options.coverageVisible
                onToggled: root.options.coverageVisible = checked
            }
            Layer {
                objectName: "videoLayerBox"
                visible: root.hasVideo
                text: qsTr("Filmed on video")
                checked: root.options.videoZoneVisible
                onToggled: root.options.videoZoneVisible = checked

                HoverHandler {
                    id: videoLayerHover
                }
                ToolTip.visible: videoLayerHover.hovered
                ToolTip.text: qsTr("The area inside the white line is on a video.\nThe white band along the track "
                                   + "shows where the drone flew at that time.")
            }
            Layer {
                text: qsTr("Camera frame")
                checked: root.options.cameraFrameVisible
                onToggled: root.options.cameraFrameVisible = checked
            }
            Layer {
                visible: root.hasVideo
                text: qsTr("Possible people")
                checked: root.options.hintsVisible
                onToggled: root.options.hintsVisible = checked
            }
            Layer {
                text: qsTr("Plan")
                checked: root.options.planVisible
                onToggled: root.options.planVisible = checked
            }
        }

        Heading {
            text: qsTr("Track color")
            Layout.topMargin: Theme.spacing / 2
        }
        PanelBox {
            objectName: "trackColorBox"
            textRole: "text"
            valueRole: "value"
            model: [
                { text: qsTr("One color"), value: TrackColors.OneColor },
                { text: qsTr("Altitude"), value: TrackColors.Altitude },
                { text: qsTr("Speed"), value: TrackColors.Speed },
                { text: qsTr("GPS accuracy"), value: TrackColors.GpsAccuracy },
            ]
            currentIndex: {
                const colorBy = root.options.trackColorBy
                return model.findIndex(choice => choice.value === colorBy)
            }
            onActivated: index => root.options.trackColorBy = model[index].value
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.topMargin: Theme.spacing / 2

            Heading {
                text: qsTr("Background")
                Layout.fillWidth: true
            }
            PanelButton {
                objectName: "resetBackgroundButton"
                text: qsTr("Reset")
                enabled: root.options.brightness !== 0 || root.options.contrast !== 0
                    || root.options.saturation !== 0
                padding: 4
                onClicked: {
                    root.options.brightness = 0
                    root.options.contrast = 0
                    root.options.saturation = 0
                }
            }
        }
        GridLayout {
            columns: 2

            Label {
                text: qsTr("Brightness")
            }
            Level {
                objectName: "brightnessSlider"
                value: root.options.brightness
                onMoved: root.options.brightness = value
            }
            Label {
                text: qsTr("Contrast")
            }
            Level {
                value: root.options.contrast
                onMoved: root.options.contrast = value
            }
            Label {
                text: qsTr("Saturation")
            }
            Level {
                from: -1
                to: 1
                value: root.options.saturation
                onMoved: root.options.saturation = value
            }
        }
        PanelButton {
            objectName: "serverButton"
            text: qsTr("Map server…")
            onClicked: root.serverRequested()
            Layout.fillWidth: true
        }
        PanelButton {
            objectName: "elevationButton"
            text: qsTr("Ground heights…")
            onClicked: root.elevationRequested()
            Layout.fillWidth: true
        }
    }
}
