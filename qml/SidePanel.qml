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
    required property CoverageCheck coverage
    required property FlightPlan plan
    required property DroneCommands commands
    required property PlanExchange exchange
    required property PlanComparison comparison
    required property RouteHeights heights
    required property HintSearch search
    property bool hasVideo: false
    required property bool connected
    property string fileText: ""

    // Drawing and planning need no flight.
    readonly property bool planOpen: current === 2 || current === 3
    readonly property bool routeOpen: open && current === 3

    property int current: 0
    // For a row whose event or message has just gone.
    property eventItem noEvent
    property messageItem noMessage
    // A click on the current tab leaves only the tabs, so that the map and the video are larger.
    property bool open: true

    signal eventSelected(int index)
    signal gapSelected(int index)
    signal outlineRequested()
    signal editingFinished()
    signal markerSelected(int index)
    signal hintSelected(int index)
    signal modelRequested()
    signal markerEditRequested(int index)
    signal planOpened()
    signal routeRequested()
    signal fenceRequested()
    signal routePointSelected(int index)
    signal momentSelected(real timeS)
    signal markerRequested()
    signal lineRequested()
    signal areaRequested()
    signal openPlanRequested()
    signal savePlanRequested()
    signal lineSelected(int index)
    signal sendRouteRequested()
    signal readRouteRequested()
    signal startRouteRequested()
    signal sendFenceRequested()
    signal siteRouteRequested(var corners)
    signal routeAlongRequested(var path)
    signal gapRouteRequested()
    signal addFlightRequested()

    function showPlan() {
        open = true
        current = 3
    }

    function showObjects() {
        open = true
        current = 2
    }

    // The groups of a tab lie on it.
    color: Theme.background
    implicitWidth: columns.implicitWidth

    component PanelTab: Button {
        id: tab

        required property int index

        checked: root.open && root.current === index
        focusPolicy: Qt.TabFocus
        display: AbstractButton.TextUnderIcon
        horizontalPadding: 2
        spacing: 4
        icon.width: 20
        icon.height: 20
        // The longest name has to fit into the narrow column.
        font.pixelSize: 11
        palette.buttonText: Theme.textMuted
        palette.brightText: Theme.text
        Accessible.role: Accessible.PageTab
        Layout.fillWidth: true
        Layout.preferredHeight: 50
        onClicked: {
            root.open = !checked
            root.current = index
        }

        background: Rectangle {
            color: tab.checked ? Theme.background : tab.hovered || tab.visualFocus ? Theme.panelRaised : Theme.panel

            Rectangle {
                width: 3
                height: parent.height
                visible: tab.checked
                color: Theme.accent
            }
        }
    }

    component Moment: Label {
        id: moment

        required property real timeS
        readonly property string dayTime: root.flight.dayTimeAt(timeS)

        text: Theme.clock(timeS)
        color: Theme.textMuted
        Layout.alignment: Qt.AlignTop

        HoverHandler {
            id: momentHover
        }
        ToolTip.visible: momentHover.hovered
        ToolTip.text: qsTr("From the start of the recording: hours, minutes, seconds.")
                      + (dayTime === "" ? "" : "\n" + qsTr("Time of day: %1").arg(dayTime))
    }

    component EmptyHint: Label {
        visible: false
        width: parent.width
        padding: Theme.spacing
        color: Theme.textMuted
        wrapMode: Text.Wrap
    }

    RowLayout {
        id: columns

        anchors.fill: parent
        spacing: 0

        Rectangle {
            color: Theme.panel
            implicitWidth: 64
            Layout.fillHeight: true

            ColumnLayout {
                width: parent.width
                spacing: 0

                PanelTab {
                    objectName: "eventsTab"
                    index: 0
                    text: qsTr("Events")
                    icon.source: "icons/triangle-exclamation-point.svg"
                }
                PanelTab {
                    objectName: "coverageTab"
                    index: 1
                    text: qsTr("Coverage")
                    icon.source: "icons/scan.svg"
                }
                PanelTab {
                    objectName: "objectsTab"
                    index: 2
                    text: qsTr("Objects")
                    icon.source: "icons/map-pin.svg"
                    onClicked: root.planOpened()
                }
                PanelTab {
                    objectName: "planTab"
                    index: 3
                    text: qsTr("Plan")
                    icon.source: "icons/route.svg"
                    onClicked: root.planOpened()
                }
                PanelTab {
                    objectName: "messagesTab"
                    index: 4
                    text: qsTr("Messages")
                    icon.source: "icons/message-square-text.svg"
                }
            }
        }

        StackLayout {
            objectName: "tabPages"
            visible: root.open
            currentIndex: root.current
            Layout.preferredWidth: 272
            Layout.fillWidth: false

            ListView {
                id: eventList

                objectName: "eventList"
                clip: true
                model: CountedModel {
                    rows: root.flight.events.length
                }
                ScrollBar.vertical: PanelScrollBar {}

                EmptyHint {
                    visible: root.flight.loaded && eventList.count === 0
                    text: qsTr("Nothing unusual found.")
                }

                delegate: ItemDelegate {
                    id: row

                    required property int index
                    readonly property eventItem modelData: root.flight.events[index] ?? root.noEvent
                    readonly property bool isNow: root.flight.positionS >= modelData.timeS
                                                  && root.flight.positionS <= modelData.endS

                    width: ListView.view.width
                    padding: Theme.spacing
                    focusPolicy: Qt.TabFocus
                    onClicked: root.eventSelected(index)

                    background: Rectangle {
                        color: row.hovered || row.visualFocus || row.isNow ? Theme.panelRaised : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: Theme.spacing

                        EventIcon {
                            warning: row.modelData.warning
                            Layout.alignment: Qt.AlignTop
                        }
                        ColumnLayout {
                            spacing: 2

                            Label {
                                text: row.modelData.title
                                textFormat: Text.PlainText
                                font.pixelSize: Theme.fontNormal
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                            Label {
                                visible: text !== ""
                                text: row.modelData.detail
                                textFormat: Text.PlainText
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontSmall
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                        Moment {
                            timeS: row.modelData.timeS
                        }
                    }
                }
            }

            CoveragePanel {
                flight: root.flight
                coverage: root.coverage
                onOutlineRequested: root.outlineRequested()
                onSiteRouteRequested: root.siteRouteRequested(root.coverage.notes.site)
                onGapRouteRequested: root.gapRouteRequested()
                onAddFlightRequested: root.addFlightRequested()
                onEditingFinished: root.editingFinished()
                onGapSelected: index => root.gapSelected(index)
            }

            ObjectsPanel {
                notes: root.coverage.notes
                plan: root.plan
                search: root.search
                hasVideo: root.hasVideo
                hasFlight: root.flight.loaded && !root.flight.onlyVideo
                placesKnown: !root.flight.onlyVideo
                onHintSelected: index => root.hintSelected(index)
                onModelRequested: root.modelRequested()
                onMarkerRequested: root.markerRequested()
                onMarkerSelected: index => root.markerSelected(index)
                onMarkerEditRequested: index => root.markerEditRequested(index)
                onLineRequested: root.lineRequested()
                onAreaRequested: root.areaRequested()
                onLineSelected: index => root.lineSelected(index)
                onRouteAlongRequested: path => root.routeAlongRequested(path)
                onRouteOverRequested: corners => root.siteRouteRequested(corners)
                onSiteChosen: corners => {
                    root.coverage.notes.site = corners
                    root.current = 1
                }
                onEditingFinished: root.editingFinished()
            }

            PlanPanel {
                plan: root.plan
                hasFlight: root.flight.loaded
                commands: root.commands
                exchange: root.exchange
                comparison: root.comparison
                heights: root.heights
                connected: root.connected
                fileText: root.fileText
                onOpenFileRequested: root.openPlanRequested()
                onSaveFileRequested: root.savePlanRequested()
                onSendRouteRequested: root.sendRouteRequested()
                onReadRouteRequested: root.readRouteRequested()
                onStartRouteRequested: root.startRouteRequested()
                onSendFenceRequested: root.sendFenceRequested()
                onRouteRequested: root.routeRequested()
                onFenceRequested: root.fenceRequested()
                onPointSelected: index => root.routePointSelected(index)
                onMomentSelected: timeS => root.momentSelected(timeS)
                onEditingFinished: root.editingFinished()
            }

            // Everything the autopilot reported. The list follows the time cursor.
            ListView {
                id: messageList

                objectName: "messageList"
                clip: true
                model: CountedModel {
                    rows: root.flight.messages.length
                }
                currentIndex: root.flight.currentMessage
                highlightMoveDuration: 0
                ScrollBar.vertical: PanelScrollBar {}

                EmptyHint {
                    visible: root.flight.loaded && messageList.count === 0
                    text: qsTr("The autopilot sent no messages.")
                }

                delegate: ItemDelegate {
                    id: messageRow

                    required property int index
                    readonly property messageItem modelData: root.flight.messages[index] ?? root.noMessage

                    width: ListView.view.width
                    padding: Theme.spacing / 2
                    leftPadding: Theme.spacing
                    rightPadding: Theme.spacing
                    focusPolicy: Qt.TabFocus
                    onClicked: root.flight.seek(modelData.timeS)

                    background: Rectangle {
                        color: messageRow.hovered || messageRow.visualFocus || messageRow.ListView.isCurrentItem
                               ? Theme.panelRaised : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: Theme.spacing

                        Label {
                            text: messageRow.modelData.text
                            textFormat: Text.PlainText
                            color: messageRow.modelData.warning ? Theme.warning : Theme.text
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        Moment {
                            timeS: messageRow.modelData.timeS
                        }
                    }
                }
            }
        }
    }
}
