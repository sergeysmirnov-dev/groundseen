// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import GroundSeen.Models

// The sign of a marker on the map and in a list. What was found in a video has its own color and a
// picture: a person or a rucksack.
Rectangle {
    id: root

    property int kind: FlightNotes.Place
    property string label // its number, or a question mark while nobody has checked it
    readonly property bool found: kind !== FlightNotes.Place

    implicitWidth: found ? 24 + labelText.implicitWidth : 22
    implicitHeight: 22
    radius: 3
    color: found ? Theme.hint : Theme.accent
    border.color: Theme.background
    border.width: 2

    Row {
        anchors.centerIn: parent
        spacing: 2

        Shape {
            visible: root.kind === FlightNotes.Person
            width: 12
            height: 14
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                fillColor: Theme.background
                strokeWidth: -1

                PathAngleArc {
                    centerX: 6
                    centerY: 3.5
                    radiusX: 3.2
                    radiusY: 3.2
                    sweepAngle: 360
                }
                PathMove { x: 0.5; y: 14 }
                PathLine { x: 0.5; y: 12 }
                PathArc { x: 4.5; y: 8; radiusX: 4; radiusY: 4 }
                PathLine { x: 7.5; y: 8 }
                PathArc { x: 11.5; y: 12; radiusX: 4; radiusY: 4 }
                PathLine { x: 11.5; y: 14 }
            }
        }
        Item {
            visible: root.kind === FlightNotes.Clue
            width: 12
            height: 14

            Rectangle {
                x: 3.5
                width: 5
                height: 6
                radius: 2.5
                color: "transparent"
                border.color: Theme.background
                border.width: 1.5
            }
            Rectangle {
                x: 1
                y: 3
                width: 10
                height: 11
                radius: 3
                color: Theme.background
            }
            Rectangle {
                x: 3
                y: 8
                width: 6
                height: 3.5
                radius: 1
                color: Theme.hint
            }
        }
        Text {
            id: labelText

            text: root.label
            color: Theme.background
            font.pixelSize: 12
            font.bold: true
        }
    }
}
