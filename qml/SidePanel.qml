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
    required property bool connected
    property string fileText: ""

    // The plan needs no flight.
    readonly property bool planOpen: tabs.currentIndex === 3

    signal eventSelected(int index)
    signal gapSelected(int index)
    signal outlineRequested()
    signal editingFinished()
    signal markerSelected(int index)
    signal markerEditRequested(int index)
    signal planOpened()
    signal routeRequested()
    signal fenceRequested()
    signal routePointSelected(int index)
    signal momentSelected(real timeS)
    signal lineRequested()
    signal openPlanRequested()
    signal savePlanRequested()
    signal lineSelected(int index)
    signal sendRouteRequested()
    signal readRouteRequested()
    signal startRouteRequested()
    signal sendFenceRequested()
    signal siteRouteRequested(var corners)
    signal gapRouteRequested()
    signal addFlightRequested()

    function showPlan() {
        tabs.currentIndex = 3
    }

    color: Theme.panel
    implicitWidth: 320

    component PanelTab: TabButton {
        id: tab

        focusPolicy: Qt.TabFocus
        contentItem: Label {
            text: tab.text
            font.pixelSize: Theme.fontNormal
            font.bold: tab.checked
            color: tab.checked ? Theme.text : Theme.textMuted
            horizontalAlignment: Text.AlignHCenter
        }
        background: Rectangle {
            color: tab.checked ? Theme.panel : Theme.background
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
                // The longest words in Russian; the other tabs share the rest.
                width: implicitWidth
            }
            PanelTab {
                objectName: "coverageTab"
                text: qsTr("Coverage")
            }
            PanelTab {
                objectName: "markersTab"
                text: qsTr("Markers")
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

            // Places that the user marked.
            ListView {
                id: markerList

                objectName: "markerList"
                clip: true
                model: root.coverage.notes.markers

                EmptyHint {
                    visible: root.flight.loaded && markerList.count === 0
                    text: qsTr("Click a place on the map to add a marker.")
                }

                delegate: ItemDelegate {
                    id: markerRow

                    required property int index
                    required property markerItem modelData

                    width: ListView.view.width
                    padding: Theme.spacing
                    focusPolicy: Qt.TabFocus
                    onClicked: root.markerSelected(index)

                    background: Rectangle {
                        color: markerRow.hovered || markerRow.visualFocus ? Theme.panelRaised : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: Theme.spacing

                        ColumnLayout {
                            spacing: 2
                            Layout.alignment: Qt.AlignTop

                            Label {
                                text: (markerRow.index + 1) + ". " + (markerRow.modelData.name || qsTr("Marker"))
                                textFormat: Text.PlainText
                                font.pixelSize: Theme.fontNormal
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                            Label {
                                visible: text !== ""
                                text: markerRow.modelData.note
                                maximumLineCount: 4
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontSmall
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                        Label {
                            text: Theme.clock(markerRow.modelData.timeS)
                            color: Theme.textMuted
                            Layout.alignment: Qt.AlignTop
                        }
                        ToolButton {
                            objectName: "editMarkerButton"
                            focusPolicy: Qt.TabFocus
                            text: "✎"
                            Accessible.name: qsTr("Edit")
                            onClicked: root.markerEditRequested(markerRow.index)
                            Layout.alignment: Qt.AlignTop
                        }
                    }
                }
            }

            PlanPanel {
                plan: root.plan
                commands: root.commands
                exchange: root.exchange
                comparison: root.comparison
                heights: root.heights
                connected: root.connected
                hasFlight: root.flight.loaded
                fileText: root.fileText
                onOpenFileRequested: root.openPlanRequested()
                onSaveFileRequested: root.savePlanRequested()
                onLineRequested: root.lineRequested()
                onLineSelected: index => root.lineSelected(index)
                onSiteChosen: corners => {
                    root.coverage.notes.site = corners
                    tabs.currentIndex = 1
                }
                onSiteRouteRequested: corners => root.siteRouteRequested(corners)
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
