// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtPositioning
import GroundSeen.Models

// Asks for the height and confirms a takeoff or a flight to a place.
Dialog {
    id: root

    required property DroneCommands commands
    required property int highestM
    required property bool hasRoute

    property var place: QtPositioning.coordinate()
    property real distanceM: 0
    readonly property bool takingOff: !place.isValid

    function takeOff() {
        place = QtPositioning.coordinate()
        heightBox.value = 10
        open()
    }

    function flyTo(coordinate, from) {
        place = coordinate
        distanceM = from.distanceTo(coordinate)
        heightBox.value = commands.heightM
        open()
    }

    title: takingOff ? qsTr("Take off") : qsTr("Fly to the place")
    modal: true
    width: 420
    onAccepted: takingOff ? commands.takeOff(heightBox.value) : commands.flyTo(place, heightBox.value)

    GridLayout {
        anchors.fill: parent
        columns: 2
        columnSpacing: Theme.spacing * 2
        rowSpacing: Theme.spacing

        Label {
            visible: !root.takingOff
            text: qsTr("Distance")
        }
        Label {
            visible: !root.takingOff
            text: qsTr("%1 m").arg(Math.round(root.distanceM))
        }
        Label {
            text: qsTr("Height above takeoff point, m")
        }
        SpinBox {
            id: heightBox

            objectName: "heightBox"
            from: 2
            to: root.highestM
            editable: true
        }
        Label {
            text: root.takingOff
                  ? qsTr("The motors start at once. Make sure that nobody is near the drone.")
                  : qsTr("The drone flies in a straight line. The program knows nothing about trees, buildings and hills.")
            color: Theme.warning
            wrapMode: Text.Wrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }
        Label {
            objectName: "routeNote"
            visible: root.takingOff && root.hasRoute
            text: qsTr("The drone goes up and waits there. To fly the route, press “Fly the route…” instead: it takes "
                       + "off by itself.")
            wrapMode: Text.Wrap
            Layout.columnSpan: 2
            Layout.fillWidth: true
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "confirmFlyButton"
            text: root.takingOff ? qsTr("Take off") : qsTr("Fly")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
