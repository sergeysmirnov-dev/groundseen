// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import GroundSeen.Models

// A hint that is alone: everything about it is in one row.
HintView {
    id: root

    // The row may disappear then, so the click has to end first.
    signal verdictGiven(int verdict)

    VerdictRow {
        checked: root.hint.verdict !== HintSearch.Unchecked
        onVerdictGiven: verdict => root.verdictGiven(verdict)
    }
}
