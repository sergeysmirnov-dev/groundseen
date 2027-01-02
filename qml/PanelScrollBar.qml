// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// Always visible when there is more than fits, so that nobody takes a part of a list for the whole.
ScrollBar {
    id: root

    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
    minimumSize: 0.1
    padding: 2

    contentItem: Rectangle {
        implicitWidth: 6
        radius: width / 2
        color: root.pressed || root.hovered ? Theme.textMuted : Theme.scrollBar
    }
}
