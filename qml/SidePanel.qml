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
    readonly property bool planOpen: tabs.currentIndex === 2 || tabs.currentIndex === 3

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
        tabs.currentIndex = 3
    }

    function showObjects() {
        tabs.currentIndex = 2
    }

    // The groups of a tab lie on it.
    color: Theme.background
    implicitWidth: 320

    component PanelTab: TabButton {
        id: tab

        focusPolicy: Qt.TabFocus
        leftPadding: 4
        rightPadding: 4
        contentItem: Label {
            text: tab.text
            font.pixelSize: Theme.fontNormal
            font.bold: tab.checked
            color: tab.checked ? Theme.text : Theme.textMuted
            horizontalAlignment: Text.AlignHCenter
        }
        background: Rectangle {
            color: tab.checked ? Theme.background : Theme.panel
        }
    }

    component EmptyHint: Label {
        visible: false
        width: parent.width
        padding: Theme.spacing
        color: Theme.textMuted
        wrapMode: Text.Wrap
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs

            Layout.fillWidth: true

            PanelTab {
                objectName: "eventsTab"
                text: qsTr("Events")
                // The words are long in Russian; the shortest one gets the rest.
                width: implicitWidth
            }
            PanelTab {
                objectName: "coverageTab"
                text: qsTr("Coverage")
                width: implicitWidth
            }
            PanelTab {
                objectName: "objectsTab"
                text: qsTr("Objects")
                width: implicitWidth
                onClicked: root.planOpened()
            }
            PanelTab {
                objectName: "planTab"
                text: qsTr("Plan")
                onClicked: root.planOpened()
            }
            PanelTab {
                objectName: "messagesTab"
                text: qsTr("Messages")
                width: implicitWidth
            }
        }

        StackLayout {
            currentIndex: tabs.currentIndex

            ListView {
                id: eventList

                objectName: "eventList"
                clip: true
                model: root.flight.events

                EmptyHint {
                    visible: root.flight.loaded && eventList.count === 0
                    text: qsTr("Nothing unusual found.")
                }

                delegate: ItemDelegate {
                    id: row

                    required property int index
                    required property eventItem modelData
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
                        Label {
                            text: Theme.clock(row.modelData.timeS)
                            color: Theme.textMuted
                            Layout.alignment: Qt.AlignTop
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
                    tabs.currentIndex = 1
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
                model: root.flight.messages
                currentIndex: root.flight.currentMessage
                highlightMoveDuration: 0

                EmptyHint {
                    visible: root.flight.loaded && messageList.count === 0
                    text: qsTr("The autopilot sent no messages.")
                }

                delegate: ItemDelegate {
                    id: messageRow

                    required property int index
                    required property messageItem modelData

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
                        Label {
                            text: Theme.clock(messageRow.modelData.timeS)
                            color: Theme.textMuted
                            Layout.alignment: Qt.AlignTop
                        }
                    }
                }
            }
        }
    }
}
