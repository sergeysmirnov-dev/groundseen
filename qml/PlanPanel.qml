// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// The next flight: a route and a fence.
ScrollView {
    id: root

    required property FlightPlan plan
    required property DroneCommands commands
    required property PlanExchange exchange
    required property PlanComparison comparison
    required property RouteHeights heights
    // The comparison and the site belong to a flight.
    required property bool hasFlight
    // A live drone that can take the plan.
    required property bool connected
    // What happened to the last file.
    property string fileText: ""

    readonly property int pointCount: plan.route.length

    signal routeRequested()
    signal fenceRequested()
    signal pointSelected(int index)
    signal momentSelected(real timeS)
    signal openFileRequested()
    signal saveFileRequested()
    signal sendRouteRequested()
    signal readRouteRequested()
    signal startRouteRequested()
    signal sendFenceRequested()
    // The user has pressed Enter in a field.
    signal editingFinished()

    contentWidth: availableWidth
    // Even an empty bar would take the clicks at the bottom of the panel.
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component PlanButton: Button {
        focusPolicy: Qt.TabFocus
        opacity: enabled ? 1 : 0.5
        Layout.fillWidth: true
    }

    // A result that belongs to a moment of the flight. A click shows this moment.
    component MomentButton: ItemDelegate {
        id: momentButton

        property real timeS: 0
        property bool warning: false

        focusPolicy: Qt.TabFocus
        leftPadding: 0
        rightPadding: 0
        topPadding: Theme.spacing / 4
        bottomPadding: Theme.spacing / 4
        contentItem: RowLayout {
            Label {
                text: Theme.clock(momentButton.timeS)
                color: Theme.textMuted
                Layout.preferredWidth: 48
            }
            Label {
                text: momentButton.text
                color: momentButton.warning ? Theme.warning : Theme.text
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
        onClicked: root.momentSelected(timeS)
        Layout.fillWidth: true
    }

    ColumnLayout {
        x: Theme.spacing / 2
        y: Theme.spacing / 2
        width: root.availableWidth - Theme.spacing
        spacing: Theme.spacing / 2

        PanelGroup {
            title: root.pointCount === 0 ? qsTr("Route") : qsTr("Route, %1").arg(Theme.distance(root.plan.lengthM))

            RowLayout {
                PlanButton {
                    objectName: "drawRouteButton"
                    text: root.pointCount === 0 ? qsTr("Draw a route") : qsTr("Add points")
                    onClicked: root.routeRequested()
                }
                PlanButton {
                    objectName: "clearRouteButton"
                    visible: root.pointCount > 0
                    text: qsTr("Clear")
                    onClicked: root.plan.clearRoute()
                }
            }
            PlanButton {
                objectName: "takeRouteButton"
                visible: root.comparison.canTakeRoute
                text: qsTr("Take the route from the recording")
                onClicked: root.comparison.takeRoute()
            }
            PanelNote {
                objectName: "routeWaysNote"
                visible: root.pointCount > 0
                text: root.plan.wayThere.length === 0
                      ? qsTr("Without the way to the first point and home: the takeoff place is not known.")
                      : root.connected ? qsTr("With the dashed ways to the first point and home.")
                      : qsTr("With the dashed ways from the takeoff place of the open flight and back.")
            }
            PanelHeading {
                text: qsTr("Height of all points, m")
            }
            PanelNumber {
                objectName: "routeHeightBox"
                from: 2
                to: 1000
                value: Math.round(root.plan.heightM)
                onValueModified: root.plan.heightM = value
                onFinished: root.editingFinished()
            }
            PanelHeading {
                text: qsTr("Speed, m/s")
            }
            PanelNumber {
                objectName: "routeSpeedBox"
                from: 0
                to: 30
                value: Math.round(root.plan.speedMps)
                // Another locale makes the box write its text again.
                locale: Qt.locale(Theme.decimalMark === "," ? "ru" : "en")
                textFromValue: value => value === 0 ? qsTr("As set in the drone") : String(value)
                valueFromText: text => parseInt(text) || 0
                validator: RegularExpressionValidator {
                    regularExpression: /\d{0,2}|\D*/
                }
                onValueModified: root.plan.speedMps = value
                onFinished: root.editingFinished()
            }
            CheckBox {
                objectName: "returnsHomeBox"
                focusPolicy: Qt.TabFocus
                text: qsTr("Return home at the end")
                checked: root.plan.returnsHome
                onToggled: root.plan.returnsHome = checked
            }
            PanelNote {
                text: qsTr("Heights are counted from the takeoff point. The program knows nothing about trees and buildings.")
            }
        }
        PanelGroup {
            objectName: "pointsGroup"
            visible: root.pointCount > 0
            title: qsTr("Points of the route")
            foldable: true
            open: false
            summary: qsTr("%1, each has its own height").arg(root.pointCount)

            Repeater {
                objectName: "routePointList"
                // A number, not the list: the rows stay when a point changes.
                model: root.pointCount

                delegate: ColumnLayout {
                    id: pointRow

                    required property int index
                    readonly property flownPointItem flown: root.comparison.points[index] ?? emptyPoint
                    property flownPointItem emptyPoint

                    spacing: 0

                    RowLayout {
                        spacing: Theme.spacing / 2

                        Button {
                            focusPolicy: Qt.TabFocus
                            flat: true
                            text: pointRow.index + 1
                            Accessible.name: qsTr("Show point %1").arg(pointRow.index + 1)
                            onClicked: root.pointSelected(pointRow.index)
                            Layout.preferredWidth: 40
                        }
                        PanelNumber {
                            objectName: "pointHeightBox"
                            from: 2
                            to: 1000
                            value: Math.round(root.plan.route[pointRow.index]?.heightM ?? 0)
                            locale: Qt.locale(Theme.decimalMark === "," ? "ru" : "en")
                            textFromValue: value => qsTr("%1 m").arg(value)
                            valueFromText: text => parseInt(text)
                            validator: RegularExpressionValidator {
                                regularExpression: /\d{1,4}\D*/
                            }
                            onValueModified: root.plan.setPointHeight(pointRow.index, value)
                            onFinished: root.editingFinished()
                        }
                        ToolButton {
                            objectName: "removePointButton"
                            focusPolicy: Qt.TabFocus
                            text: "✕"
                            Accessible.name: qsTr("Remove point %1").arg(pointRow.index + 1)
                            onClicked: root.plan.removePoint(pointRow.index)
                        }
                    }
                    PanelNote {
                        visible: root.heights.known
                        text: qsTr("%1 m above the ground").arg(Math.round(root.heights.pointsM[pointRow.index] ?? 0))
                        Layout.leftMargin: 40 + Theme.spacing / 2
                    }
                    MomentButton {
                        objectName: "flownPointButton"
                        visible: root.comparison.reachedCount > 0
                        warning: !pointRow.flown.reached
                        timeS: pointRow.flown.timeS
                        text: pointRow.flown.reached ? qsTr("Flown at %1 m").arg(Math.round(pointRow.flown.heightM))
                                                     : qsTr("Missed by %1").arg(Theme.distance(pointRow.flown.distanceM))
                        Layout.leftMargin: 40 + Theme.spacing / 2
                    }
                }
            }
        }
        PanelGroup {
            title: qsTr("Fence")

            PanelNote {
                text: qsTr("The drone must not leave this area.")
            }
            RowLayout {
                PlanButton {
                    objectName: "drawFenceButton"
                    text: root.plan.fence.length > 0 ? qsTr("Outline again") : qsTr("Outline the fence")
                    onClicked: root.fenceRequested()
                }
                PlanButton {
                    objectName: "clearFenceButton"
                    visible: root.plan.fence.length > 0
                    text: qsTr("Clear")
                    onClicked: root.plan.fence = []
                }
            }
        }
        PanelGroup {
            id: checkGroup

            readonly property var problems: root.plan.problems.concat(root.heights.problems)

            visible: problems.length > 0 || root.plan.errorText !== "" || heightsNote.text !== ""
            title: qsTr("Check of the plan")

            Repeater {
                objectName: "planProblems"
                model: checkGroup.problems

                delegate: Label {
                    required property string modelData

                    text: modelData
                    color: Theme.warning
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            Label {
                visible: text !== ""
                text: root.plan.errorText
                color: Theme.warning
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            PanelNote {
                id: heightsNote

                objectName: "routeHeightsNote"
                visible: text !== ""
                text: root.heights.missingFile !== ""
                      ? qsTr("The height above the ground is not checked: the folder has no file %1.").arg(root.heights.missingFile)
                      : root.heights.notLoaded
                      ? qsTr("The height above the ground is not checked: the ground heights could not be loaded.")
                      : !root.heights.known ? ""
                      : (root.heights.takeoffKnown ? qsTr("Above the ground: from %1 to %2 m.")
                                                   : qsTr("Above the ground: from %1 to %2 m, if the drone takes off at point 1."))
                            .arg(Math.round(root.heights.lowestM)).arg(Math.round(root.heights.highestM))
            }
        }
        PanelGroup {
            visible: root.connected
            title: qsTr("Drone")

            PanelNote {
                visible: !root.commands.enabled
                text: qsTr("To send the plan, turn on the commands on the map.")
            }
            GridLayout {
                visible: root.commands.enabled
                columns: 2
                uniformCellWidths: true

                PlanButton {
                    objectName: "sendRouteButton"
                    text: qsTr("Send the route…")
                    enabled: root.pointCount > 0 && !root.exchange.busy && !root.commands.flyingRoute
                    onClicked: root.sendRouteRequested()
                }
                PlanButton {
                    objectName: "readRouteButton"
                    text: qsTr("Read the route")
                    enabled: !root.exchange.busy
                    onClicked: root.readRouteRequested()
                }
                PlanButton {
                    objectName: "sendFenceButton"
                    text: root.plan.fence.length > 0 ? qsTr("Send the fence…") : qsTr("Remove the fence…")
                    enabled: !root.exchange.busy
                    onClicked: root.sendFenceRequested()
                }
                PlanButton {
                    objectName: "startRouteButton"
                    text: qsTr("Fly the route…")
                    // Only what is on the screen may be flown.
                    enabled: root.exchange.routeInDrone && !root.commands.flyingRoute
                             && (root.commands.canTakeOff || root.commands.canFly)
                    onClicked: root.startRouteRequested()
                }
            }
            PanelNote {
                objectName: "sendFirstNote"
                visible: root.commands.enabled && root.pointCount > 0 && !root.exchange.routeInDrone
                         && !root.exchange.busy
                text: qsTr("To fly this route, send it to the drone first.")
            }
            Label {
                objectName: "exchangeStatus"
                visible: text !== ""
                text: root.exchange.statusText
                color: root.exchange.failed ? Theme.warning : Theme.text
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
        PanelGroup {
            visible: root.hasFlight && (root.comparison.points.length > 0 || root.plan.fence.length > 0)
            title: qsTr("The open flight against the plan")

            ColumnLayout {
                id: flownColumn

                readonly property PlanComparison result: root.comparison

                spacing: 0

                PanelNote {
                    visible: flownColumn.result.points.length > 0
                    text: flownColumn.result.reachedCount === 0
                          ? qsTr("The drone reached no point of this route.")
                          : qsTr("Points reached within 5 m: %1 of %2")
                                .arg(flownColumn.result.reachedCount).arg(flownColumn.result.points.length)
                }
                MomentButton {
                    objectName: "farthestButton"
                    visible: !isNaN(flownColumn.result.farthestM)
                    timeS: flownColumn.result.farthestS
                    text: qsTr("Farthest from the route: %1").arg(Theme.distance(flownColumn.result.farthestM))
                }
                Repeater {
                    objectName: "fenceExitList"
                    model: flownColumn.result.fenceExits

                    delegate: MomentButton {
                        required property timelineSpan modelData

                        warning: true
                        timeS: modelData.startS
                        text: qsTr("Outside the fence for %1").arg(Theme.clock(Math.max(1, modelData.endS - modelData.startS)))
                    }
                }
                PanelNote {
                    visible: root.plan.fence.length > 0 && flownColumn.result.fenceExits.length === 0
                    text: qsTr("The drone stayed inside the fence.")
                }
            }
        }
        PanelGroup {
            title: qsTr("Files for other programs: GeoJSON, KML")

            RowLayout {
                PlanButton {
                    text: qsTr("Open a file…")
                    onClicked: root.openFileRequested()
                }
                PlanButton {
                    text: qsTr("Save as…")
                    onClicked: root.saveFileRequested()
                }
            }
            PanelNote {
                visible: text !== ""
                text: root.fileText
            }
        }
    }
}
