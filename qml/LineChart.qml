// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import GroundSeen.Models

// Draws a curve so that the whole time line takes the full width.
Item {
    id: root

    required property chartData chartData
    required property real durationS
    // The newest value of a live flight, y is NaN without one.
    property point newest: Qt.point(0, NaN)
    property color color: Theme.accent

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: 1.5
            fillColor: "transparent"

            PathMultiline {
                paths: root.chartData.pathsIn(root.durationS, root.width, root.height)
            }
        }
        ShapePath {
            strokeColor: root.color
            strokeWidth: 1.5
            fillColor: "transparent"

            PathPolyline {
                path: root.chartData.tipIn(root.newest, root.durationS, root.width, root.height)
            }
        }
    }
}
