// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

Rectangle {
    id: root

    required property FlightReplay flight
    // Rows of the video that belongs to the flight.
    property list<timelineSpan> videoSpans
    // Their parts that somebody has watched.
    property list<timelineSpan> watchedSpans
    // Where the part begins that is being watched now, or NaN.
    property real newestWatchedS: NaN
    // Places where there may be a person.
    property HintGroupList hintGroups
    property bool allCharts: false

    color: Theme.panel
    implicitHeight: content.implicitHeight + 2 * Theme.spacing

    component Chart: Item {
        id: chart

        required property string name
        required property chartData chartData
        // Value under the mouse, NaN if there is none.
        required property real hoverValue
        property int decimals: 0
        // Of a live flight, NaN otherwise.
        property real newestValue: NaN

        Layout.fillWidth: true
        Layout.preferredHeight: 64

        Rectangle {
            anchors.fill: parent
            color: Theme.background
            radius: 3
        }
        LineChart {
            anchors.fill: parent
            anchors.topMargin: 22
            anchors.bottomMargin: 4
            chartData: chart.chartData
            durationS: root.flight.timeScaleS
            newest: Qt.point(root.flight.durationS, chart.newestValue)
        }
        Row {
            x: 6
            y: 3
            spacing: 8

            Label {
                text: chart.name
                color: Theme.textMuted
                font.pixelSize: Theme.fontSmall
            }
            Label {
                text: isNaN(chart.hoverValue) ? "" : Theme.number(chart.hoverValue, chart.decimals)
                font.pixelSize: Theme.fontSmall
            }
        }
        Label {
            anchors.right: parent.right
            anchors.rightMargin: 6
            y: 3
            visible: root.flight.loaded
            text: qsTr("max %1").arg(chart.chartData.maximum)
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
    }

    component SpanRow: Item {
        id: spanRow

        required property list<timelineSpan> spans
        property color barColor: Theme.panelRaised
        property color textColor: Theme.text

        Layout.fillWidth: true
        Layout.preferredHeight: 22

        Repeater {
            model: spanRow.spans

            Rectangle {
                id: span

                required property timelineSpan modelData

                x: plot.xAt(modelData.startS)
                width: Math.max(1, plot.xAt(modelData.growing ? root.flight.durationS : modelData.endS) - x - 2)
                height: spanRow.height
                radius: 3
                color: spanRow.barColor

                Label {
                    anchors.centerIn: parent
                    width: Math.max(0, Math.min(implicitWidth, parent.width - 4))
                    text: span.modelData.name
                    color: spanRow.textColor
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
    }

    RowLayout {
        id: content

        anchors.fill: parent
        anchors.margins: Theme.spacing
        spacing: Theme.spacing

        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 150
            Layout.fillWidth: false

            RowLayout {
                IconButton {
                    objectName: "playButton"
                    display: AbstractButton.IconOnly
                    text: root.flight.playing || root.flight.following ? qsTr("Pause") : qsTr("Play")
                    icon.source: root.flight.playing || root.flight.following ? "icons/pause.svg" : "icons/play.svg"
                    Layout.preferredWidth: 72
                    enabled: root.flight.loaded
                    onClicked: root.flight.togglePlaying()
                }
                PanelBox {
                    objectName: "speedBox"
                    model: [1, 2, 5, 10, 20]
                    displayText: currentValue + "x"
                    Layout.preferredWidth: 72
                    onActivated: root.flight.playbackSpeed = currentValue
                    // Gives the keyboard back to playback control.
                    popup.onClosed: focus = false
                }
            }
            // One place for both, so that the charts do not jump.
            Item {
                implicitHeight: 28
                Layout.fillWidth: true

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !nowButton.visible
                    spacing: 6

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: liveMark.visible
                        width: 8
                        height: width
                        radius: width / 2
                        color: Theme.accent
                    }
                    Label {
                        id: liveMark

                        objectName: "liveMark"
                        visible: root.flight.live && root.flight.following
                        text: Theme.live
                        color: Theme.accent
                        font.pixelSize: Theme.fontNormal
                    }
                    Label {
                        // A live flight has no end yet.
                        text: Theme.clock(root.flight.positionS)
                              + (liveMark.visible ? "" : " / " + Theme.clock(root.flight.durationS))
                        font.pixelSize: Theme.fontNormal
                    }
                }
                IconButton {
                    id: nowButton

                    objectName: "nowButton"
                    anchors.fill: parent
                    padding: 4
                    visible: root.flight.live && root.flight.loaded && !root.flight.following
                    text: qsTr("Back to live")
                    icon.source: "icons/skip-forward.svg"
                    onClicked: root.flight.seek(root.flight.durationS)
                }
            }
            IconButton {
                objectName: "chartsButton"
                icon.source: "icons/chart-line.svg"
                text: root.allCharts ? qsTr("Fewer charts") : qsTr("More charts")
                Layout.fillWidth: true
                onClicked: root.allCharts = !root.allCharts
            }
        }

        Item {
            id: plot

            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            implicitHeight: rows.implicitHeight

            // Moment under the mouse, NaN when it is elsewhere.
            readonly property real hoverS: seekArea.containsMouse && root.flight.loaded
                                           ? Math.max(0, Math.min(root.flight.durationS,
                                                                  seekArea.mouseX / width * root.flight.timeScaleS))
                                           : NaN
            // For the curves of a live flight, NaN otherwise.
            readonly property real newestS: root.flight.live ? root.flight.durationS : NaN

            function xAt(timeS: real): real {
                return root.flight.timeScaleS > 0 ? timeS / root.flight.timeScaleS * width : 0
            }

            ColumnLayout {
                id: rows

                width: parent.width
                spacing: 4

                SpanRow {
                    spans: root.flight.phases
                }
                SpanRow {
                    spans: root.flight.modes
                    visible: root.allCharts
                }
                SpanRow {
                    id: videoRow

                    objectName: "videoRow"
                    spans: root.videoSpans
                    barColor: Theme.film
                    textColor: Theme.filmText
                    visible: spans.length > 0
                }
                Chart {
                    name: qsTr("Altitude, m")
                    chartData: root.flight.altitudeChart
                    hoverValue: root.flight.altitudeAt(plot.hoverS)
                    newestValue: root.flight.altitudeAt(plot.newestS)
                    decimals: 1
                }
                Chart {
                    name: qsTr("Speed, m/s")
                    chartData: root.flight.speedChart
                    hoverValue: root.flight.speedAt(plot.hoverS)
                    newestValue: root.flight.speedAt(plot.newestS)
                    decimals: 1
                    visible: root.allCharts
                }
                Chart {
                    name: qsTr("Battery, %")
                    chartData: root.flight.batteryChart
                    hoverValue: root.flight.batteryAt(plot.hoverS)
                    newestValue: root.flight.batteryAt(plot.newestS)
                    visible: root.allCharts
                }
                Chart {
                    name: qsTr("Link, %")
                    chartData: root.flight.linkChart
                    hoverValue: root.flight.linkAt(plot.hoverS)
                    newestValue: root.flight.linkAt(plot.newestS)
                    visible: root.allCharts
                }
                Item {
                    id: timeMarks

                    Layout.fillWidth: true
                    Layout.preferredHeight: 16

                    Repeater {
                        model: root.flight.loaded
                               ? Math.floor(root.flight.timeScaleS / root.flight.timeMarkStepS) + 1 : 0

                        Label {
                            required property int index
                            readonly property real timeS: index * root.flight.timeMarkStepS

                            x: Math.max(0, Math.min(plot.width - width, plot.xAt(timeS) - width / 2))
                            text: Theme.clock(timeS)
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                }
            }

            Repeater {
                model: root.flight.events

                Rectangle {
                    required property eventItem modelData

                    x: plot.xAt(modelData.timeS) - 1
                    y: 26
                    width: 2
                    height: plot.height - y - timeMarks.height
                    color: modelData.warning ? Theme.warning : Theme.textMuted
                }
            }

            Repeater {
                objectName: "watchedLines"
                model: videoRow.visible ? root.watchedSpans : []

                Rectangle {
                    required property timelineSpan modelData

                    x: plot.xAt(modelData.startS)
                    y: videoRow.y + videoRow.height - height
                    width: Math.max(1, plot.xAt(modelData.endS) - x)
                    height: 4
                    color: Theme.accent
                }
            }
            Rectangle {
                visible: videoRow.visible && !isNaN(root.newestWatchedS)
                x: visible ? plot.xAt(root.newestWatchedS) : 0
                y: videoRow.y + videoRow.height - height
                width: visible ? Math.max(0, plot.xAt(root.flight.positionS) - x) : 0
                height: 4
                color: Theme.accent
            }

            Repeater {
                objectName: "hintTicks"
                model: videoRow.visible ? root.hintGroups : null

                Rectangle {
                    required property hintGroupItem group

                    x: plot.xAt(Math.max(group.timeS, 0)) - 3 // a video may begin earlier
                    y: videoRow.y
                    width: 6
                    height: videoRow.height
                    color: Theme.hint
                    border.color: Theme.background
                }
            }

            Rectangle {
                x: plot.xAt(root.flight.positionS) - 1
                width: 2
                height: parent.height - timeMarks.height
                color: Theme.text
            }

            Rectangle {
                visible: !isNaN(plot.hoverS)
                x: visible ? plot.xAt(plot.hoverS) : 0
                width: 1
                height: parent.height - timeMarks.height
                color: Theme.textMuted
            }
            Label {
                objectName: "hoverTime"
                visible: !isNaN(plot.hoverS)
                x: visible ? Math.max(0, Math.min(plot.width - width, plot.xAt(plot.hoverS) - width / 2)) : 0
                anchors.bottom: parent.bottom
                leftPadding: 4
                rightPadding: 4
                text: visible ? Theme.clock(plot.hoverS) : ""
                font.pixelSize: Theme.fontSmall
                background: Rectangle {
                    color: Theme.panelRaised
                    radius: 3
                }
            }

            MouseArea {
                id: seekArea

                objectName: "seekArea"
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onPressed: mouse => seekTo(mouse.x)
                onPositionChanged: mouse => {
                    if (pressed)
                        seekTo(mouse.x)
                }

                ToolTip {
                    objectName: "videoRowTip"
                    parent: videoRow
                    x: Math.max(0, Math.min(seekArea.mouseX + 12, videoRow.width - width))
                    y: -height - 4
                    delay: 500
                    visible: seekArea.containsMouse && !seekArea.pressed && videoRow.visible
                             && seekArea.mouseY >= videoRow.y && seekArea.mouseY < videoRow.y + videoRow.height
                    text: qsTr("White: the recorded video. Blue line: what you have watched of it.\n"
                               + "While you look at an earlier moment, the recording goes on, but the new part stays not watched.")
                }

                function seekTo(x: real) {
                    root.flight.seek(x / width * root.flight.timeScaleS)
                }
            }
        }
    }
}
