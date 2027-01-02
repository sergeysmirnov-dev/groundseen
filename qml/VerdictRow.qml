// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import GroundSeen.Models

// Everything that the operator can say about a hint, or about a whole group.
Flow {
    id: root

    property bool checked: false
    property string buttonName: "verdictButton"

    signal verdictGiven(int verdict)

    spacing: 4
    Layout.fillWidth: true

    Repeater {
        model: root.checked ? [HintSearch.Unchecked] : [HintSearch.Person, HintSearch.Clue, HintSearch.Mistake]

        VerdictButton {
            required property int modelData

            objectName: root.buttonName + verdict
            verdict: modelData
            onClicked: root.verdictGiven(verdict)
        }
    }
}
