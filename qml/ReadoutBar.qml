// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// Vehicle state at the time cursor.
Rectangle {
    id: root

    required property FlightReplay flight

    // During a flight these numbers must not be taken for the present ones.
    readonly property bool past: flight.live && flight.loaded && !flight.following

    color: past ? Theme.past : Theme.panel
    implicitHeight: 52

    function known(value: real, text: string): string {
        return isNaN(value) ? "–" : text
    }

    component Readout: ColumnLayout {
        id: readout

        required property string name
        required property string value
        property bool warning: false

        spacing: 2
        Layout.fillWidth: true

        Label {
            text: readout.name
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
        RowLayout {
            spacing: 6

            EventIcon {
                visible: readout.warning
            }
            Label {
                text: readout.value
                color: readout.warning ? Theme.warning : Theme.text
                font.pixelSize: Theme.fontLarge
            }
        }
    }

    RowLayout {
        // On a wide screen the values stay together.
        width: Math.min(parent.width - 2 * Theme.spacing, 160 * visibleChildren.length)
        // Keeps the values in place while the numbers change.
        uniformCellSizes: true
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.leftMargin: Theme.spacing

        Readout {
            objectName: "pastReadout"
            visible: root.past
            name: qsTr("In the past")
            value: Theme.clock(root.flight.positionS)
            warning: true
        }
        Readout {
            name: qsTr("Altitude")
            value: root.known(root.flight.altitudeM, qsTr("%1 m").arg(Theme.whole(root.flight.altitudeM)))
        }
        Readout {
            name: qsTr("Above ground")
            // The narrowest window has no room for one more value next to a long name of a mode.
            visible: !isNaN(root.flight.heightAboveGroundM) && root.width >= (root.past ? 820 : 720)
            value: qsTr("%1 m").arg(Theme.whole(root.flight.heightAboveGroundM))
        }
        Readout {
            name: qsTr("Speed")
            value: root.known(root.flight.speedMps, qsTr("%1 m/s").arg(Theme.number(root.flight.speedMps, 1)))
        }
        Readout {
            name: qsTr("Heading")
            // Rounding may give 360, which is written as 0.
            value: root.known(root.flight.headingDeg, qsTr("%1°").arg(Math.round(root.flight.headingDeg) % 360))
        }
        Readout {
            name: qsTr("Battery")
            // Some autopilots only know the voltage.
            value: !isNaN(root.flight.batteryPercent)
                   ? qsTr("%1%").arg(root.flight.batteryPercent.toFixed(0))
                   : root.known(root.flight.batteryVoltageV, qsTr("%1 V").arg(Theme.number(root.flight.batteryVoltageV, 1)))
            warning: root.flight.batteryPercent < 20
        }
        Readout {
            name: qsTr("GPS")
            value: root.flight.gpsLost ? qsTr("Lost")
                 : root.flight.satellites < 0 ? "–" : qsTr("%1 sat").arg(root.flight.satellites)
            warning: root.flight.gpsLost
        }
        Readout {
            name: qsTr("Link")
            value: root.flight.linkLost ? qsTr("Lost")
                 : root.known(root.flight.linkPercent, qsTr("%1%").arg(root.flight.linkPercent.toFixed(0)))
            warning: root.flight.linkLost
        }
        Readout {
            name: qsTr("Mode")
            value: root.flight.mode === "" ? "–" : root.flight.mode
        }
    }
}
