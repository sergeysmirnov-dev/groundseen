// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Name of a field or a group in the side panel.
Label {
    color: Theme.textMuted
    font.pixelSize: Theme.fontSmall
    elide: Text.ElideRight
    Layout.fillWidth: true
    Layout.topMargin: Theme.spacing / 2
}
