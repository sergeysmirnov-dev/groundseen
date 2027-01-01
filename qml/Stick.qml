// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// A stick for a mouse, a finger or four keys. It counts from the place where it was pressed, so a
// press alone moves nothing. Returns to the middle when released.
Rectangle {
    id: root

    // Up, down, left, right: what the stick does and the letter of the key.
    required property list<string> words
    required property list<string> letters
    // The letters that are pressed now.
    property list<string> pressedLetters: []

    // From -1 to 1, right and up are positive.
    readonly property real across: pulled ? shift.x / travel : keyOf(3) - keyOf(2)
    readonly property real along: pulled ? -shift.y / travel : keyOf(0) - keyOf(1)
    readonly property bool held: pulled || letters.some(letter => pressedLetters.includes(letter))

    property bool small: false // no room for the words
    property bool pulled: false
    property point shift
    readonly property real travel: width / 2 - knob.width / 2

    // Whoever holds the stick has to press it again.
    function letGo() {
        pulled = false
    }

    function keyOf(index: int): int {
        return enabled && pressedLetters.includes(letters[index]) ? 1 : 0
    }

    implicitWidth: small ? 108 : 160
    implicitHeight: implicitWidth
    radius: width / 2
    color: Theme.panelRaised
    border.color: held ? Theme.accent : Theme.border
    opacity: enabled ? 1 : 0.5
    onEnabledChanged: letGo()

    component Way: Column {
        id: way

        required property int index

        spacing: 2

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !root.small
            text: root.words[way.index]
            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 20
            height: 18
            radius: 3
            color: root.keyOf(way.index) ? Theme.accent : Theme.panel
            border.color: Theme.border

            Label {
                anchors.centerIn: parent
                text: root.letters[way.index]
                color: root.keyOf(way.index) ? Theme.background : Theme.text
                font.pixelSize: Theme.fontSmall
            }
        }
    }

    Way {
        index: 0
        anchors.horizontalCenter: parent.horizontalCenter
        y: 8
    }
    Way {
        index: 1
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
    }
    Way {
        index: 2
        anchors.verticalCenter: parent.verticalCenter
        x: 8
    }
    Way {
        index: 3
        anchors.verticalCenter: parent.verticalCenter
        anchors.right: parent.right
        anchors.rightMargin: 8
    }

    Rectangle {
        id: knob

        // Two keys at once do not push it out of the circle.
        readonly property real shrink: root.travel / Math.max(1, Math.hypot(root.across, root.along))

        width: root.width / 4
        height: width
        radius: width / 2
        color: root.held ? Theme.accent : Theme.textMuted
        x: (root.width - width) / 2 + root.across * shrink
        y: (root.height - height) / 2 - root.along * shrink
    }

    MultiPointTouchArea {
        anchors.fill: parent
        maximumTouchPoints: 1
        touchPoints: TouchPoint {
            id: finger
        }
        onPressed: {
            root.shift = Qt.point(0, 0)
            root.pulled = true
        }
        // Otherwise the map below takes the movement.
        onGestureStarted: gesture => gesture.grab()
        onUpdated: {
            const x = finger.x - finger.startX
            const y = finger.y - finger.startY
            const shrink = Math.max(1, Math.hypot(x, y) / root.travel)
            root.shift = Qt.point(x / shrink, y / shrink)
        }
        onReleased: root.letGo()
        onCanceled: root.letGo()
    }
}
