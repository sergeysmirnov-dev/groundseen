// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick.Controls.Basic

// One button of an ActionRow.
Action {
    // The button is called nameButton and its place in the menu nameItem.
    required property string name
    // Makes sense now. A disabled action is shown pale, this one is not shown at all.
    property bool offered: true
}
