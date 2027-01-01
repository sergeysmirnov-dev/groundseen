// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Confirms everything that changes the plan in the drone or on the screen.
Dialog {
    id: root

    required property FlightPlan plan
    required property DroneCommands commands
    required property PlanExchange exchange
    required property RouteHeights heights

    enum Question { SendRoute, ReadRoute, StartRoute, SendFence }
    property int question: PlanDialog.SendRoute

    readonly property bool hasFence: plan.fence.length > 0

    readonly property string highestText: {
        const heights = plan.route.map(point => point.heightM)
        return qsTr("%1 m").arg(Math.round(heights.length > 0 ? Math.max(...heights) : 0))
    }

    function ask(what: int) {
        question = what
        open()
    }

    title: {
        switch (question) {
        case PlanDialog.SendRoute:
            return qsTr("Send the route to the drone")
        case PlanDialog.ReadRoute:
            return qsTr("Read the route from the drone")
        case PlanDialog.StartRoute:
            return qsTr("Fly the route")
        default:
            return hasFence ? qsTr("Send the fence to the drone") : qsTr("Remove the fence from the drone")
        }
    }
    modal: true
    width: 460
    onAccepted: {
        switch (question) {
        case PlanDialog.SendRoute:
            exchange.sendRoute()
            break
        case PlanDialog.ReadRoute:
            exchange.readRoute()
            break
        case PlanDialog.StartRoute:
            commands.startRoute()
            break
        case PlanDialog.SendFence:
            exchange.sendFence()
            break
        }
    }

    component Paragraph: Label {
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        Paragraph {
            objectName: "planSummary"
            visible: root.question === PlanDialog.SendRoute || root.question === PlanDialog.StartRoute
            text: qsTr("Points: %1. Length: %2. Highest point: %3 above the takeoff point.")
                  .arg(root.plan.route.length).arg(Theme.distance(root.plan.lengthM)).arg(root.highestText)
        }
        Repeater {
            model: root.question === PlanDialog.ReadRoute ? []
                 : root.question === PlanDialog.SendFence ? root.plan.problems
                 : root.plan.problems.concat(root.heights.problems)

            delegate: Paragraph {
                required property string modelData

                text: modelData
                color: Theme.warning
            }
        }
        Paragraph {
            text: {
                switch (root.question) {
                case PlanDialog.SendRoute:
                    return qsTr("The route replaces the one stored in the drone. Nothing moves until you press “Fly the route…”.")
                case PlanDialog.ReadRoute:
                    return qsTr("The route on the screen will be replaced.")
                case PlanDialog.StartRoute:
                    return root.commands.canTakeOff
                        ? qsTr("The drone takes off by itself and flies from point to point. The motors start at once. Make "
                               + "sure that nobody is near it.")
                        : qsTr("The drone goes on with its route from where it was interrupted, or from the beginning: "
                               + "this depends on its settings.")
                default:
                    return root.hasFence
                        ? qsTr("The fence replaces the one stored in the drone and is turned on until the drone is "
                               + "restarted. What the drone does at the border depends on its settings.")
                        : qsTr("The drone will no longer keep to a drawn area.")
                }
            }
            color: root.question === PlanDialog.StartRoute ? Theme.warning : Theme.text
        }
        Paragraph {
            visible: root.question === PlanDialog.StartRoute
            text: root.heights.known ? qsTr("The program knows nothing about trees and buildings on the way.")
                                     : qsTr("The program knows nothing about trees, buildings and hills on the way.")
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "confirmPlanButton"
            text: {
                switch (root.question) {
                case PlanDialog.ReadRoute:
                    return qsTr("Read")
                case PlanDialog.StartRoute:
                    return qsTr("Fly")
                case PlanDialog.SendFence:
                    return root.hasFence ? qsTr("Send") : qsTr("Remove")
                default:
                    return qsTr("Send")
                }
            }
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
