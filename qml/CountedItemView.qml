// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQml
import QtQml.Models
import QtLocation

// Its delegates get only an index. A view that gets a list makes all its items anew when the list
// changes, and new items of a map appear a moment later. This one makes only the difference. Qt takes
// the removed ones away with the next change, so a delegate without data has to be invisible.
MapItemView {
    id: root

    property int count: 0

    function follow() {
        while (rows.count < count)
            rows.append({})
        if (rows.count > count)
            rows.remove(count, rows.count - count)
    }

    model: ListModel {
        id: rows
    }
    onCountChanged: follow()
    Component.onCompleted: follow()
}
