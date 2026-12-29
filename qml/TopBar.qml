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
    required property LiveLink link
    required property Language language
    required property FlightVideo video
    property bool hasVideo: false
    property bool videoOpen: false

    signal openRequested()
    signal connectRequested()
    signal videoRequested()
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

        Rectangle {
            objectName: "liveSign"
            visible: root.flight.live
            color: "transparent"
            border.color: Theme.accent
            radius: 3
            implicitWidth: liveText.implicitWidth + 12
            implicitHeight: liveText.implicitHeight + 6

            Label {
                id: liveText

                anchors.centerIn: parent
                text: qsTr("Live")
            }
        }
        Label {
            text: root.flight.onlyVideo ? root.flight.title
                : root.flight.loaded ? qsTr("Flight of %1").arg(root.flight.title) : Application.name
            font.pixelSize: Theme.fontNormal
            elide: Text.ElideMiddle
            Layout.maximumWidth: 360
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
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Item {
            Layout.fillWidth: true
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("Open log…")
            enabled: !root.link.active
            opacity: enabled ? 1 : 0.5
            onClicked: root.openRequested()
        }
        Button {
            objectName: "videoButton"
            visible: root.flight.loaded || root.link.active
            focusPolicy: Qt.TabFocus
            text: root.hasVideo ? (root.videoOpen ? qsTr("Hide video") : qsTr("Show video"))
                : root.link.active ? qsTr("Camera…") : qsTr("Add video…")
            onClicked: root.videoRequested()
        }
        Button {
            objectName: "linkButton"
            focusPolicy: Qt.TabFocus
            text: root.link.active ? qsTr("Disconnect") : qsTr("Connect…")
            onClicked: root.link.active ? root.link.stop() : root.connectRequested()
        }
        Button {
            focusPolicy: Qt.TabFocus
            text: qsTr("PDF report…")
            enabled: root.flight.loaded && !root.flight.onlyVideo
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

                MenuItem {
                    objectName: "limitsItem"
                    text: qsTr("Limits…")
                    onTriggered: root.limitsRequested()
                }
                MenuSeparator {}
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
