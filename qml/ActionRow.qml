// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Buttons in one row. Those that do not fit are in a menu at the end, the last ones first.
Item {
    id: root

    property list<RowAction> actions
    readonly property int spacing: Theme.spacing / 2
    readonly property var offered: Array.from(actions).filter(action => action.offered)
    // The first offered actions have a button.
    readonly property int buttonCount: {
        const widths = offered.map(action => buttons.count > 0 ? buttons.itemAt(actions.indexOf(action)).implicitWidth : 0)
        const widthOf = count => widths.slice(0, count).reduce((sum, width) => sum + width + spacing, -spacing)
        if (widthOf(widths.length) <= width)
            return widths.length
        let count = widths.length - 1
        while (count > 0 && widthOf(count) + spacing + moreButton.implicitWidth > width)
            --count
        return count
    }

    signal menuClosed()

    implicitHeight: Theme.controlHeight

    Row {
        spacing: root.spacing

        Repeater {
            id: buttons

            model: root.actions

            PanelButton {
                required property RowAction modelData
                readonly property int place: root.offered.indexOf(modelData)

                objectName: modelData.name + "Button"
                visible: place >= 0 && place < root.buttonCount
                action: modelData
            }
        }
        PanelButton {
            id: moreButton

            objectName: "moreButton"
            implicitWidth: implicitContentWidth + leftPadding + rightPadding + Theme.spacing
            visible: root.buttonCount < root.offered.length
            text: qsTr("More")
            onClicked: menu.visible ? menu.close() : menu.open()
            onVisibleChanged: menu.close()

            Menu {
                id: menu

                y: -height - 4
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                onClosed: root.menuClosed()

                Repeater {
                    model: root.actions

                    MenuItem {
                        required property RowAction modelData

                        objectName: modelData.name + "Item"
                        visible: root.offered.indexOf(modelData) >= root.buttonCount
                        height: visible ? implicitHeight : 0
                        action: modelData
                    }
                }
            }
        }
    }
}
