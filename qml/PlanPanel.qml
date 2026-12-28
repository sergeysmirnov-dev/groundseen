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

    readonly property int pointCount: plan.route.length

    signal routeRequested()
    signal fenceRequested()
    signal pointSelected(int index)
    // The user has pressed Enter in a field.
    signal editingFinished()

    contentWidth: availableWidth
    // Even an empty bar would take the clicks at the bottom of the panel.
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component PlanButton: Button {
        focusPolicy: Qt.TabFocus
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
            model: root.plan.problems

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
            text: qsTr("Heights are counted from the takeoff point. The program knows nothing about trees and buildings.")
        }

        PanelHeading {
            visible: root.pointCount > 0
            text: qsTr("Points and their height")
        }
        Repeater {
            objectName: "routePointList"
            // A number, not the list: the rows stay when a point changes.
            model: root.pointCount

            delegate: RowLayout {
                id: pointRow

                required property int index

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
        }
        Item {
            implicitHeight: Theme.spacing
        }
    }
}
