// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQml
import QtQml.Models

// Rows without data for a view whose delegates get only an index. A view that gets a list makes all its
// items anew when the list changes: a map blinks and a scrolled list jumps to its beginning. This one
// makes only the difference.
ListModel {
    id: root

    property int rows: 0

    function follow() {
        while (count < rows)
            append({})
        if (count > rows)
            remove(rows, count - rows)
    }

    onRowsChanged: follow()
    Component.onCompleted: follow()
}
