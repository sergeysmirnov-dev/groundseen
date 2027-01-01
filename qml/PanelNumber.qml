// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A number that the user can type or change with the buttons.
SpinBox {
    id: root

    // The user has pressed Enter.
    signal finished()

    implicitHeight: Theme.controlHeight
    editable: true
    Keys.onReturnPressed: root.finished()
    Keys.onEnterPressed: root.finished()
    Layout.fillWidth: true
}
