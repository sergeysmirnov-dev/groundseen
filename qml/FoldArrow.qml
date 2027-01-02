// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes

// Points down when something can be opened and up when it can be closed.
Shape {
    id: root

    property bool open: false
    property bool highlighted: false

    rotation: open ? 180 : 0
    preferredRendererType: Shape.CurveRenderer
    Layout.preferredWidth: 14
    Layout.preferredHeight: 8

    ShapePath {
        fillColor: "transparent"
        strokeColor: root.highlighted ? Theme.text : Theme.textMuted
        strokeWidth: 2
        startX: 1
        startY: 1

        PathLine { x: 7; y: 7 }
        PathLine { x: 13; y: 1 }
    }
}
