// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtLocation
import QtPositioning
import QtTest
import GroundSeen.Map

Item {
    id: root

    width: 800
    height: 600

    readonly property var corner: QtPositioning.coordinate(47, 8)

    BaseMap {
        id: view

        anchors.fill: parent
        // Nothing listens on this port, so the test needs no network.
        tileUrl: "http://127.0.0.1:9/{z}/{x}/{y}.png"
        attribution: "Test data"
        map.center: root.corner
        map.zoomLevel: 15

        GeoImage {
            id: picture

            coordinate: root.corner
            longitudeSpanDeg: 0.01
            Component.onCompleted: view.map.addMapItem(picture)
        }
    }

    OutlineEditor {
        id: editor
        view: view
    }

    SignalSpy {
        id: clicks
        target: view
        signalName: "clicked"
    }

    SignalSpy {
        id: outlines
        target: editor
        signalName: "finished"
    }

    TestCase {
        name: "BaseMap"
        when: windowShown

        function init() {
            view.map.zoomLevel = 15
            view.map.bearing = 0
            clicks.clear()
            outlines.clear()
        }

        function at(x: real, y: real): var {
            return view.map.toCoordinate(Qt.point(x, y), false)
        }

        function test_pictureFillsItsArea_data() {
            return [
                { tag: "plain", zoom: 15, bearing: 0 },
                { tag: "zoomed", zoom: 17.4, bearing: 0 },
                { tag: "turned", zoom: 16, bearing: 40 },
            ]
        }

        function test_pictureFillsItsArea(data) {
            // An empty picture has no size, so the item itself stands in for it.
            picture.sourceItem.implicitWidth = 100
            picture.sourceItem.implicitHeight = 50
            view.map.zoomLevel = data.zoom
            view.map.bearing = data.bearing
            wait(50)
            const drawn = picture.sourceItem.mapToItem(view.map, 100, 0)
            const expected = view.map.fromCoordinate(QtPositioning.coordinate(47, 8.01), false)
            fuzzyCompare(drawn.x, expected.x, 0.1)
            fuzzyCompare(drawn.y, expected.y, 0.1)
        }

        function test_clickGivesThePlace() {
            mouseClick(view, 400, 300)
            compare(clicks.count, 1)
            fuzzyCompare(clicks.signalArguments[0][0].latitude, 47, 1e-4)
            fuzzyCompare(clicks.signalArguments[0][0].longitude, 8, 1e-4)
        }

        function test_dragIsNotAClick() {
            mouseDrag(view, 400, 300, 80, 40)
            compare(clicks.count, 0)
            tryVerify(() => !view.map.center.isValid || view.map.center.distanceTo(root.corner) > 10)
            wait(600) // the map slides on for half a second
            view.map.center = root.corner
        }

        function test_attributionIsVisible() {
            const notice = findChild(view, "attribution")
            tryVerify(() => notice.visible && notice.width > 20 && notice.height > 5)
        }

        function test_addressOfTheTileServer_data() {
            return [
                { tag: "plain", url: "https://a/{z}/{x}/{y}.png", result: "https://a/%z/%x/%y.png" },
                { tag: "with key", url: "https://a/{z}/{x}/{y}.jpg?key=K",
                  result: "https://a/%z/%x/%y.jpg?key=K#.png" },
            ]
        }

        function test_addressOfTheTileServer(data) {
            compare(view.pluginUrl(data.url), data.result)
            verify(view.cacheFolder(data.url) !== view.cacheFolder(view.defaultTileUrl))
        }

        function test_firstCornerClosesTheOutline() {
            editor.start(true, [])
            for (const point of [[100, 100], [300, 100], [300, 300]])
                editor.addCorner(at(point[0], point[1]))
            compare(editor.corners.length, 3)
            editor.addCorner(at(104, 103))
            compare(outlines.count, 1)
            compare(outlines.signalArguments[0][0].length, 3)
            verify(outlines.signalArguments[0][1])
            verify(!editor.active)
        }

        function test_outlineNeedsThreeCorners() {
            editor.start(true, [])
            editor.addCorner(at(100, 100))
            editor.addCorner(at(300, 100))
            editor.finish()
            compare(outlines.count, 0)
            verify(editor.active)
            editor.removeCorner()
            compare(editor.corners.length, 1)
            editor.cancel()
            verify(!editor.active)
            compare(editor.corners.length, 0)
        }
    }
}
