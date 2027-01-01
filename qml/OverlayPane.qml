// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// A panel on top of the map. The mouse and the wheel do not reach the map below: a pane alone takes
// the click but lets the map have the movement.
Pane {
    id: root

    readonly property MouseArea shield: MouseArea {
        parent: root
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        preventStealing: true
        onWheel: wheel => { wheel.accepted = true }
    }

    Component.onCompleted: contentItem.z = 1 // above the shield
}
