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
    // A live drone that can take the plan.
    required property bool connected
    // A site belongs to a flight.
    required property bool hasFlight
    // What happened to the last file.
    property string fileText: ""

    readonly property int pointCount: plan.route.length

    signal routeRequested()
    signal fenceRequested()
    signal pointSelected(int index)
    signal momentSelected(real timeS)
    signal lineRequested()
    signal lineSelected(int index)
    signal siteChosen(var corners)
    signal siteRouteRequested(var corners)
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
        x: Theme.spacing
        width: root.availableWidth - 2 * Theme.spacing
        spacing: Theme.spacing / 2

        PanelHeading {
            text: root.pointCount === 0 ? qsTr("Route") : qsTr("Route, %1").arg(Theme.distance(root.plan.lengthM))
        }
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

        PanelHeading {
            text: qsTr("Fence: the drone must not leave this area")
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

        Repeater {
            objectName: "planProblems"
            model: root.plan.problems.concat(root.heights.problems)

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
            objectName: "routeHeightsNote"
            visible: text !== ""
            text: root.heights.missingFile !== ""
                  ? qsTr("The height above the ground is not checked: the folder has no file %1.").arg(root.heights.missingFile)
                  : !root.heights.known ? ""
                  : (root.heights.takeoffKnown ? qsTr("Above the ground: from %1 to %2 m.")
                                               : qsTr("Above the ground: from %1 to %2 m, if the drone takes off at point 1."))
                        .arg(Math.round(root.heights.lowestM)).arg(Math.round(root.heights.highestM))
        }

        PanelHeading {
            visible: root.connected
            text: qsTr("Drone")
        }
        PanelNote {
            visible: root.connected && !root.commands.enabled
            text: qsTr("To send the plan, turn on the commands on the map.")
        }
        GridLayout {
            visible: root.connected && root.commands.enabled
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
                text: qsTr("Start the route…")
                // Only what is on the screen may be flown.
                enabled: root.exchange.routeInDrone && !root.commands.flyingRoute
                         && (root.commands.canTakeOff || root.commands.canFly)
                onClicked: root.startRouteRequested()
            }
        }
        Label {
            objectName: "exchangeStatus"
            visible: text !== ""
            text: root.exchange.statusText
            color: root.exchange.failed ? Theme.warning : Theme.text
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        PanelNote {
            text: qsTr("Heights are counted from the takeoff point. The program knows nothing about trees and buildings.")
        }

        PanelHeading {
            visible: flownColumn.visible
            text: qsTr("The open flight against the plan")
        }
        ColumnLayout {
            id: flownColumn

            readonly property PlanComparison result: root.comparison

            visible: root.hasFlight && (result.points.length > 0 || root.plan.fence.length > 0)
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

        PanelHeading {
            text: qsTr("Lines on the map")
        }
        PlanButton {
            objectName: "drawLineButton"
            text: qsTr("Draw a line or measure")
            onClicked: root.lineRequested()
        }
        Repeater {
            objectName: "lineList"
            model: root.plan.lines.length

            delegate: RowLayout {
                id: lineRow

                required property int index
                readonly property planLineItem line: root.plan.lines[index] ?? emptyLine
                property planLineItem emptyLine

                // Typing breaks a binding, so the text is set again when the line changes.
                onLineChanged: nameField.text = line.name

                spacing: Theme.spacing / 2

                TextField {
                    id: nameField

                    objectName: "lineNameField"
                    placeholderText: lineRow.line.closed ? qsTr("Area") : qsTr("Line")
                    onEditingFinished: root.plan.renameLine(lineRow.index, text)
                    onAccepted: root.editingFinished()
                    Layout.fillWidth: true
                }
                Label {
                    text: Theme.distance(lineRow.line.lengthM)
                }
                ToolButton {
                    id: lineMenuButton

                    objectName: "lineMenuButton"
                    focusPolicy: Qt.TabFocus
                    text: "⋮"
                    Accessible.name: qsTr("More")
                    onClicked: lineMenu.open()

                    Menu {
                        id: lineMenu

                        y: lineMenuButton.height

                        MenuItem {
                            text: qsTr("Show on the map")
                            onTriggered: root.lineSelected(lineRow.index)
                        }
                        MenuItem {
                            text: qsTr("Use as the route")
                            onTriggered: root.plan.routePath = lineRow.line.path
                        }
                        MenuItem {
                            enabled: lineRow.line.path.length > 2
                            text: qsTr("Make a route over this area…")
                            onTriggered: root.siteRouteRequested(lineRow.line.path)
                        }
                        MenuItem {
                            enabled: lineRow.line.path.length > 2
                            text: qsTr("Use as the fence")
                            onTriggered: root.plan.fence = lineRow.line.path
                        }
                        MenuItem {
                            enabled: root.hasFlight && lineRow.line.path.length > 2
                            text: qsTr("Use as the site to check")
                            onTriggered: root.siteChosen(lineRow.line.path)
                        }
                        MenuItem {
                            objectName: "deleteLineItem"
                            text: qsTr("Delete")
                            onTriggered: root.plan.removeLine(lineRow.index)
                        }
                    }
                }
            }
        }

        PanelHeading {
            text: qsTr("Exchange with other programs: GeoJSON, KML")
        }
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

        PanelHeading {
            visible: root.pointCount > 0
            text: qsTr("Points and their height")
        }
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
        Item {
            implicitHeight: Theme.spacing
        }
    }
}
