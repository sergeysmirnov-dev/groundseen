// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import GroundSeen.Models

// What the operator says about a hint or about a group of them.
PanelButton {
    required property int verdict

    objectName: "verdictButton" + verdict
    text: verdict === HintSearch.Person ? qsTr("Person")
        : verdict === HintSearch.Clue ? qsTr("Clue")
        : verdict === HintSearch.Mistake ? qsTr("Nothing")
        : qsTr("Take back")
    // All three fit into one line.
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: 28
    padding: 7
    font.pixelSize: Theme.fontSmall
}
