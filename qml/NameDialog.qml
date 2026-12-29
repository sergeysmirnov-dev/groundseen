// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// Another name for a line or an area.
Dialog {
    id: root

    property int lineIndex: -1

    signal renamed(int lineIndex, string name)

    function rename(index: int, name: string) {
        lineIndex = index
        nameField.text = name
        open()
    }

    title: qsTr("Rename")
    modal: true
    width: 320
    onOpened: {
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    onAccepted: renamed(lineIndex, nameField.text)

    TextField {
        id: nameField

        objectName: "lineNameField"
        width: parent.width
        placeholderText: qsTr("Name")
        maximumLength: 80
        onAccepted: root.accept()
    }

    footer: DialogButtonBox {
        Button {
            text: qsTr("Save")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
