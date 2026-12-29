// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtLocation

// Draws an area or a line point by point. The owner passes map clicks to addCorner().
QtObject {
    id: root

    required property MapView view
    property bool active: false
    property bool closed: true
    // A line that becomes an area when the user clicks its first point.
    property bool mayClose: false
    property var corners: []
    property color color: "#e8590c"

    signal finished(var corners, bool closed)

    // Goes on from the given points.
    function start(isClosed: bool, first: var, isClosable = false) {
        closed = isClosed
        mayClose = isClosable
        corners = first
        active = true
    }

    function addCorner(coordinate) {
        // A click on the first corner closes the area.
        if ((closed || mayClose) && corners.length >= 3) {
            const first = view.map.fromCoordinate(corners[0], false)
            const click = view.map.fromCoordinate(coordinate, false)
            if (Math.hypot(first.x - click.x, first.y - click.y) < 12) {
                closed = true
                finish()
                return
            }
        }
        corners = corners.concat([coordinate])
    }

    function removeCorner() {
        corners = corners.slice(0, -1)
    }

    function finish() {
        if (!active || corners.length < (closed ? 3 : 2))
            return
        active = false
        finished(corners, closed)
        corners = []
    }

    function cancel() {
        active = false
        corners = []
    }

    readonly property MapPolyline outline: MapPolyline {
        // Drawn closed as soon as there is an area to see.
        path: root.closed && root.corners.length > 2 ? root.corners.concat([root.corners[0]]) : root.corners
        line.width: 2
        line.color: root.color
        z: 2
    }

    readonly property MapItemView handles: MapItemView {
        model: root.corners
        delegate: MapQuickItem {
            required property var modelData

            coordinate: modelData
            anchorPoint: Qt.point(5, 5)
            z: 2
            sourceItem: Rectangle {
                width: 10
                height: 10
                radius: 5
                color: "#ffffff"
                border.width: 2
                border.color: root.color
            }
        }
    }

    Component.onCompleted: {
        view.map.addMapItem(outline)
        view.map.addMapItemView(handles)
    }
}
