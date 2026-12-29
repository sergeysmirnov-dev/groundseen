// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Makes a route of parallel strips over an area or over its gaps, or a route along a line.
Dialog {
    id: root

    required property FlightPlan plan
    required property CoverageCheck coverage

    function ask(area: var) {
        route.area = area
        route.heightM = plan.heightM
        open()
    }

    function askAlong(line: var) {
        route.line = line
        route.heightM = plan.heightM
        open()
    }

    function askForGaps() {
        route.onlyGaps = true
        route.heightM = plan.heightM
        open()
    }

    readonly property bool alongLine: route.line.length > 0

    // The gaps of a live flight change all the time, there is no need to follow them.
    onClosed: {
        route.onlyGaps = false
        route.line = []
    }

    title: alongLine ? qsTr("Route along the line") : route.onlyGaps ? qsTr("Route over the gaps") : qsTr("Route over the site")
    modal: true
    width: 460
    onAccepted: route.apply()

    component Paragraph: Label {
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    SiteRoute {
        id: route

        plan: root.plan
        coverage: root.coverage
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacing

        GridLayout {
            columns: 2
            columnSpacing: Theme.spacing * 2
            rowSpacing: Theme.spacing

            Label {
                text: qsTr("Height above takeoff point, m")
            }
            SpinBox {
                objectName: "siteRouteHeightBox"
                from: 2
                to: 1000
                stepSize: 5
                editable: true
                value: Math.round(route.heightM)
                onValueModified: route.heightM = value
            }
            Label {
                visible: !root.alongLine
                text: qsTr("Overlap of the strips, %")
            }
            SpinBox {
                visible: !root.alongLine
                from: 0
                to: 90
                stepSize: 5
                editable: true
                value: route.overlapPercent
                onValueModified: route.overlapPercent = value
            }
        }
        Paragraph {
            objectName: "siteRouteSummary"
            text: route.possible && root.alongLine
                    ? qsTr("Length: %1. The picture covers %2 m on each side of the line.")
                          .arg(Theme.distance(route.lengthM)).arg(Theme.number(route.frameWidthM / 2, 0))
                : route.possible ? qsTr("Strips: %1. Length: %2.").arg(route.stripCount).arg(Theme.distance(route.lengthM))
                : route.tooLong ? qsTr("Too many strips for one route: fly higher or split the site.")
                : qsTr("There is nothing left to film.")
            color: route.possible ? Theme.text : Theme.warning
        }
        Paragraph {
            objectName: "siteRouteDetail"
            text: (route.detailed ? qsTr("Detail: %1 cm per pixel, you asked for %2.")
                                  : qsTr("Detail: only %1 cm per pixel, you asked for %2. Fly lower."))
                      .arg(Theme.number(route.cmPerPixel, 1)).arg(Theme.number(root.coverage.requiredCmPerPixel, 1))
            color: route.detailed ? Theme.text : Theme.warning
        }
        Paragraph {
            text: qsTr("For a camera that looks straight down, with its wide side across the flight: %1°, %2 pixels wide. "
                       + "Change it in the Coverage tab.")
                      .arg(Theme.number(route.viewAngleDeg, 0)).arg(root.coverage.usedSize.width)
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "makeSiteRouteButton"
            text: qsTr("Make the route")
            enabled: route.possible
            opacity: enabled ? 1 : 0.5
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
