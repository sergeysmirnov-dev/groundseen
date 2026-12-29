// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A stick for a mouse or a finger. It counts from the place where it was pressed, so a press
// alone moves nothing. Returns to the middle when released.
Rectangle {
    id: root

    // From -1 to 1, right and up are positive.
    readonly property real across: held ? knob.shiftX / travel : 0
    readonly property real along: held ? -knob.shiftY / travel : 0
    property bool held: false

    readonly property real travel: width / 2 - knob.width / 2

    // Whoever holds the stick has to press it again.
    function letGo() {
        held = false
    }

    implicitWidth: 130
    implicitHeight: 130
    radius: width / 2
    color: Theme.panelRaised
    border.color: held ? Theme.accent : Theme.border
    opacity: enabled ? 1 : 0.5
    onEnabledChanged: letGo()

    Rectangle {
        id: knob

        readonly property real pulledX: finger.point.position.x - finger.point.pressPosition.x
        readonly property real pulledY: finger.point.position.y - finger.point.pressPosition.y
        readonly property real shrink: Math.max(1, Math.hypot(pulledX, pulledY) / root.travel)
        readonly property real shiftX: pulledX / shrink
        readonly property real shiftY: pulledY / shrink

        width: 44
        height: width
        radius: width / 2
        color: root.held ? Theme.accent : Theme.textMuted
        x: (root.width - width) / 2 + (root.held ? shiftX : 0)
        y: (root.height - height) / 2 + (root.held ? shiftY : 0)
    }

    PointHandler {
        id: finger

        acceptedButtons: Qt.LeftButton
        onActiveChanged: root.held = active
    }
    DragHandler {
        // Only keeps the movement away from the map below, which would slide.
        target: null
        dragThreshold: 0
        grabPermissions: PointerHandler.TakeOverForbidden
    }
}
