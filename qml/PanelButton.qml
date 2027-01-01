// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// A button that is lower than in dialogs and leaves the keyboard to the playback after a click.
Button {
    implicitHeight: Theme.controlHeight
    opacity: enabled ? 1 : 0.5
    focusPolicy: Qt.TabFocus
}
