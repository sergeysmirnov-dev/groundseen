// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtLocation

// Its delegates get only an index and stay when the data changes: new items of a map appear a moment
// later. Qt takes the removed ones away with the next change, so a delegate without data has to be
// invisible.
MapItemView {
    id: root

    property int count: 0

    model: CountedModel {
        rows: root.count
    }
}
