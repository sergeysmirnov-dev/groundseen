// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

Rectangle {
    id: root

    required property FlightReplay flight
    required property Language language

    signal openRequested()
    signal limitsRequested()
    signal reportRequested()
    signal aboutRequested()
    // The keyboard is free again.
    signal menuClosed()

    component LanguageItem: MenuItem {
        required property string code

        checkable: true
        checked: root.language.code === code
        onTriggered: {
            root.language.code = code
            checked = Qt.binding(() => root.language.code === code)
        }
    }

    color: Theme.panel
    implicitHeight: 52

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacing
        anchors.rightMargin: Theme.spacing
        spacing: Theme.spacing * 2

        Label {
            text: root.flight.loaded ? qsTr("Flight of %1").arg(root.flight.title) : Application.name
            font.pixelSize: Theme.fontNormal
        }
        Label {
            visible: root.flight.loaded
            text: qsTr("Duration %1").arg(Theme.clock(root.flight.durationS))
            color: Theme.textMuted
        }
        RowLayout {
            visible: root.flight.warningCount > 0
            spacing: 6

            EventIcon {}
            Label {
                text: qsTr("%n warning(s)", "", root.flight.warningCount)
                color: Theme.warning
            }
        }
        Label {
            // Below 1 KB the number would round to zero.
            visible: root.flight.skippedBytes > 0
            text: qsTr("Damaged data skipped: %1 KB").arg(Math.ceil(root.flight.skippedBytes / 1024))
            color: Theme.warning
        }
        Item {
            Layout.fillWidth: true
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("Open log…")
            onClicked: root.openRequested()
        }
        Button {
            objectName: "limitsButton"
            focusPolicy: Qt.TabFocus
            text: qsTr("Limits…")
            onClicked: root.limitsRequested()
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("PDF report…")
            enabled: root.flight.loaded
            opacity: enabled ? 1 : 0.5
            onClicked: root.reportRequested()
        }
        Button {
            id: menuButton

            objectName: "menuButton"
            focusPolicy: Qt.TabFocus
            text: "☰"
            Accessible.name: qsTr("Menu")
            onClicked: menu.visible ? menu.close() : menu.open()
            Layout.preferredWidth: height

            Menu {
                id: menu

                x: menuButton.width - width
                y: menuButton.height + 4
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                onClosed: root.menuClosed()

                // Names of languages are not translated: everyone has to find their own.
                LanguageItem {
                    objectName: "englishItem"
                    text: "English"
                    code: "en"
                }
                LanguageItem {
                    objectName: "russianItem"
                    text: "Русский"
                    code: "ru"
                }
                MenuSeparator {}
                MenuItem {
                    objectName: "aboutItem"
                    text: qsTr("About %1…").arg(Application.name)
                    onTriggered: root.aboutRequested()
                }
            }
        }
    }
}
