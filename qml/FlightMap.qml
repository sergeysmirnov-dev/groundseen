// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtLocation
import QtPositioning
import QtQuick.Controls.Basic
import QtQuick.Shapes
import GroundSeen.Map
import GroundSeen.Models

BaseMap {
    id: root

    // Objects with "path" and "color".
    property list<trackPieceItem> trackPieces
    // The newest part of the track, one such object.
    property trackPieceItem trackTail
    // A dark edge keeps light colors readable.
    property bool trackEdgeVisible: false
    property list<eventItem> markers
    property var vehicle: QtPositioning.coordinate()
    property real headingDeg: 0
    // Where the drone really is while an earlier moment is shown, or invalid.
    property var vehicleNow: QtPositioning.coordinate()

    property coverageImage coverage
    // What the videos of the flight show, and where the drone flew at that time.
    property coverageImage videoZone
    property list<trackPieceItem> videoTracks
    property bool videoZoneVisible: true
    property var site: []
    // Ground area that the camera sees at the moment.
    property var cameraFrame: []
    property var place: QtPositioning.coordinate()
    // Marked by the user: objects with "coordinate" and "name".
    property alias places: placeView.model
    // Where there may be a person.
    property alias hints: hintSigns.hints

    property bool trackVisible: true
    property bool markersVisible: true
    property bool coverageVisible: true
    property bool cameraFrameVisible: true
    property bool placesVisible: true
    property bool hintsVisible: true

    // The plan of the next flight.
    property var routePath: []
    // From the start to the first point and from the last one home, or empty.
    property var wayThere: []
    property var wayBack: []
    property var fence: []
    // Objects with "path", "closed" and "name".
    property alias lines: lineView.model
    property bool planVisible: true
    // The points of the route can be dragged.
    property bool routeEditable: false

    // What the user draws on the map.
    enum Drawing { Site, Route, Fence, Line, Area, Marker }
    property int drawing: FlightMap.Site

    // The user is drawing: clicks add corners. The editor itself stays inside,
    // because the debug build of Qt 6.12.1 may stop when another file reads its properties.
    readonly property bool outlining: editor.active
    // The debug build of Qt 6.12.1 may stop at start when another file reads a property of BaseMap.
    readonly property size creditSize: attributionSize

    signal markerClicked(int index)
    signal placeClicked(var coordinate)
    signal placeMarkerClicked(int index)
    signal hintClicked(int number)
    signal outlineFinished(int drawing, var corners, bool closed)
    signal markerPlaced(var coordinate)
    signal routePointMoved(int index, var coordinate)

    // A route goes on from its points, everything else starts again.
    function startOutline(what: int) {
        drawing = what
        editor.start(what === FlightMap.Site || what === FlightMap.Fence || what === FlightMap.Area,
                     what === FlightMap.Route ? routePath : [], what === FlightMap.Line)
    }

    function cancelOutline() {
        editor.cancel()
    }

    function finishOutline() {
        editor.finish()
    }

    function removeOutlineCorner() {
        editor.removeCorner()
    }

    onClicked: coordinate => {
        if (!editor.active) {
            placeClicked(coordinate)
        } else if (drawing === FlightMap.Marker) {
            editor.cancel()
            markerPlaced(coordinate)
        } else {
            editor.addCorner(coordinate)
        }
    }

    function showCoordinate(coordinate) {
        map.center = coordinate
    }

    // Several hints come apart when the map is closer. Those in one place never do.
    function openHintSign(sign) {
        if (sign.splitZoom > map.maximumZoomLevel) {
            hintClicked(sign.best)
            return
        }
        dragged()
        map.center = sign.coordinate
        map.zoomLevel = sign.splitZoom
    }

    // The path that fills the map, until somebody moves the map.
    property var fittedPath: []
    property var fittedCenter
    property real fittedZoom: 0

    function showPath(path) {
        if (path.length < 2)
            return
        map.fitViewportToGeoShape(QtPositioning.rectangle(path), 60)
        // A drone that has just begun to fly has a path of one metre.
        map.zoomLevel = Math.min(map.zoomLevel, 18)
        fittedPath = path
        fittedCenter = map.center
        fittedZoom = map.zoomLevel
    }

    // A panel next to the map was opened or closed.
    function fitAgain() {
        if (fittedPath.length > 1 && width > 120 && height > 120 && map.zoomLevel === fittedZoom
                && map.center.distanceTo(fittedCenter) < 1)
            showPath(fittedPath)
    }

    onWidthChanged: Qt.callLater(fitAgain)
    onHeightChanged: Qt.callLater(fitAgain)

    // Qt Location has no dashed lines.
    function dashesOf(way) {
        const count = 12
        const dashes = []
        if (way.length !== 2)
            return dashes
        const place = part => QtPositioning.coordinate(
            way[0].latitude + (way[1].latitude - way[0].latitude) * part,
            way[0].longitude + (way[1].longitude - way[0].longitude) * part)
        for (let i = 0; i < count; ++i)
            dashes.push([place((i + 0.2) / count), place((i + 0.8) / count)])
        return dashes
    }

    // Default home position of the ArduPilot simulator.
    map.center: QtPositioning.coordinate(-35.3633, 149.1652)
    map.zoomLevel: 16.5

    OutlineEditor {
        id: editor

        view: root
        onFinished: (corners, closed) => root.outlineFinished(root.drawing, corners, closed)
    }

    OutlineBar {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Theme.spacing
        visible: editor.active
        cornerCount: editor.corners.length
        closed: editor.closed
        mayClose: editor.mayClose
        single: root.drawing === FlightMap.Marker
        lengthM: {
            let sum = 0
            for (let i = 1; i < editor.corners.length; ++i)
                sum += editor.corners[i - 1].distanceTo(editor.corners[i])
            return sum
        }
        onUndoRequested: editor.removeCorner()
        onFinishRequested: editor.finish()
        onCancelRequested: editor.cancel()
    }

    GeoImage {
        id: coverageItem

        coordinate: root.coverage.northWest
        image: root.coverage.image
        longitudeSpanDeg: root.coverage.longitudeSpanDeg
        visible: root.coverageVisible && root.coverage.northWest.isValid
    }

    GeoImage {
        id: videoZoneItem

        coordinate: root.videoZone.northWest
        image: root.videoZone.image
        longitudeSpanDeg: root.videoZone.longitudeSpanDeg
        visible: root.videoZoneVisible && root.videoZone.northWest.isValid
    }

    MapPolygon {
        id: siteItem

        path: root.site
        visible: root.coverageVisible && root.site.length > 2 && !(editor.active && root.drawing === FlightMap.Site)
        color: "transparent"
        border.width: 2
        border.color: "#202020"
    }

    MapPolygon {
        id: fenceItem

        path: root.fence
        visible: root.planVisible && root.fence.length > 2 && !(editor.active && root.drawing === FlightMap.Fence)
        color: "transparent"
        border.width: 3
        border.color: Theme.fence
    }

    // Readable on any map.
    component MapLabel: Text {
        textFormat: Text.PlainText
        color: Theme.background
        style: Text.Outline
        styleColor: "#ffffff"
        font.pixelSize: Theme.fontNormal
        font.bold: true
    }

    MapItemView {
        id: lineView

        delegate: MapItemGroup {
            id: drawnLine

            required property planLineItem modelData

            MapPolyline {
                path: drawnLine.modelData.closed ? drawnLine.modelData.path.concat([drawnLine.modelData.path[0]])
                                            : drawnLine.modelData.path
                visible: root.planVisible
                line.width: 3
                line.color: Theme.line
            }
            MapQuickItem {
                id: lineNameItem

                coordinate: drawnLine.modelData.namePlace
                visible: root.planVisible && drawnLine.modelData.name !== ""
                // The name of a line stands above it, the name of an area is in the middle.
                anchorPoint: Qt.point(lineName.width / 2, lineName.height * (drawnLine.modelData.closed ? 0.5 : 1.1))
                sourceItem: MapLabel {
                    id: lineName

                    objectName: "lineName"
                    text: drawnLine.modelData.name
                }
            }
        }
    }

    MapPolyline {
        id: routeItem

        path: root.routePath
        visible: root.planVisible && root.routePath.length > 0 && !(editor.active && root.drawing === FlightMap.Route)
        line.width: 3
        line.color: Theme.route
    }

    // In the air the way to the first point begins at the drone and changes all the time.
    CountedItemView {
        id: wayView

        readonly property var dashes: root.dashesOf(root.wayThere).concat(root.dashesOf(root.wayBack))

        count: dashes.length
        delegate: MapPolyline {
            required property int index

            objectName: "wayDash"
            path: wayView.dashes[index] ?? []
            visible: routeItem.visible && path.length > 0
            line.width: 3
            line.color: Theme.route
        }
    }

    MapQuickItem {
        id: homeItem

        coordinate: root.wayBack[1] ?? root.wayThere[0] ?? QtPositioning.coordinate()
        visible: routeItem.visible && coordinate.isValid
        anchorPoint: Qt.point(11, 11)
        sourceItem: Rectangle {
            objectName: "homeSign"
            width: 22
            height: 22
            radius: 3
            color: Theme.background
            border.color: Theme.route
            border.width: 2

            Text {
                anchors.centerIn: parent
                text: "H"
                color: Theme.route
                font.pixelSize: 12
                font.bold: true
            }
        }
    }

    CountedItemView {
        id: routePointView

        // A point must not disappear while it is dragged.
        count: root.routePath.length
        delegate: MapQuickItem {
            id: routePoint

            required property int index

            function follow() {
                coordinate = Qt.binding(() => root.routePath[index] ?? QtPositioning.coordinate())
            }

            visible: routeItem.visible && coordinate.isValid
            anchorPoint: Qt.point(11, 11)
            z: 1
            Component.onCompleted: follow()

            sourceItem: Rectangle {
                objectName: "routePointSign"
                width: 22
                height: 22
                radius: 11
                color: Theme.route
                border.color: Theme.background
                border.width: 2

                Text {
                    anchors.centerIn: parent
                    text: routePoint.index + 1
                    color: Theme.background
                    font.pixelSize: 11
                    font.bold: true
                }
                HoverHandler {
                    enabled: root.routeEditable
                    cursorShape: Qt.SizeAllCursor
                }
            }

            DragHandler {
                enabled: root.routeEditable && !root.outlining
                // Starts before the map and does not give the movement away, or the map would
                // slide away afterwards.
                dragThreshold: 2
                grabPermissions: PointerHandler.TakeOverForbidden
                onActiveChanged: {
                    if (active)
                        return
                    root.routePointMoved(routePoint.index, routePoint.coordinate)
                    routePoint.follow()
                }
            }
        }
    }

    MapPolygon {
        id: frameItem

        path: root.cameraFrame
        visible: root.cameraFrameVisible && root.cameraFrame.length > 2
        color: "#40ffffff"
        border.width: 2
        border.color: "#ffffff"
    }

    MapQuickItem {
        id: placeItem

        coordinate: root.place
        visible: coordinate.isValid
        anchorPoint: Qt.point(9, 9)
        z: 2
        sourceItem: Rectangle {
            width: 18
            height: 18
            radius: 9
            color: "transparent"
            border.width: 3
            border.color: Theme.background

            Rectangle {
                anchors.centerIn: parent
                width: 6
                height: 6
                radius: 3
                color: Theme.background
            }
        }
    }

    // A white band with a dark edge under the track, readable on any map.
    CountedItemView {
        id: videoTrackView

        count: root.videoTracks.length
        delegate: MapItemGroup {
            id: videoTrack

            required property int index
            readonly property var path: root.videoTracks[index]?.path ?? []

            visible: root.trackVisible && root.videoZoneVisible

            MapPolyline {
                path: videoTrack.path
                line.width: 13
                line.color: Theme.filmText
            }
            MapPolyline {
                path: videoTrack.path
                line.width: 10
                line.color: Theme.film
            }
        }
    }

    CountedItemView {
        id: edgeView

        count: root.trackPieces.length
        delegate: MapPolyline {
            required property int index

            path: root.trackPieces[index]?.path ?? []
            visible: root.trackVisible && root.trackEdgeVisible
            line.width: 7
            line.color: Theme.background
        }
    }

    CountedItemView {
        id: pieceView

        count: root.trackPieces.length
        delegate: MapPolyline {
            required property int index

            path: root.trackPieces[index]?.path ?? []
            visible: root.trackVisible
            line.width: root.trackEdgeVisible ? 4 : 3
            line.color: root.trackPieces[index]?.color ?? "transparent"
        }
    }

    MapPolyline {
        id: tailItem

        path: root.trackTail.path
        visible: root.trackVisible && root.trackTail.path.length > 1
        line.width: root.trackEdgeVisible ? 4 : 3
        line.color: root.trackTail.color
    }

    CountedItemView {
        id: markerView

        count: root.markers.length
        delegate: MapQuickItem {
            id: marker

            required property int index
            property eventItem noEvent
            readonly property eventItem event: root.markers[index] ?? noEvent

            coordinate: event.coordinate
            visible: root.markersVisible && coordinate.isValid
            anchorPoint: Qt.point(dot.width / 2, dot.height / 2)

            sourceItem: EventIcon {
                id: dot

                implicitWidth: 22
                warning: marker.event.warning
                border.color: Theme.background
                border.width: 2

                HoverHandler {
                    id: hover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    // Takes the click for itself, the map under it gets nothing.
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    enabled: !root.outlining
                    onTapped: root.markerClicked(marker.index)
                }
                ToolTip.visible: hover.hovered
                ToolTip.text: marker.event.title
            }
        }
    }

    HintSigns {
        id: hintSigns

        zoomLevel: root.map.zoomLevel
    }

    CountedItemView {
        id: hintView

        objectName: "hintView"
        count: hintSigns.signs.length
        delegate: MapQuickItem {
            id: hintMarker

            required property int index
            property hintSignItem noSign
            readonly property hintSignItem sign: hintSigns.signs[index] ?? noSign

            coordinate: sign.coordinate
            visible: root.hintsVisible && coordinate.isValid
            anchorPoint: Qt.point(hintSign.width / 2, hintSign.height / 2)

            sourceItem: MarkerSign {
                id: hintSign

                objectName: "hintSign"
                kind: FlightNotes.Person
                label: hintMarker.sign.count > 1 ? hintMarker.sign.count + "?" : "?"

                HoverHandler {
                    id: hintHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    enabled: !root.outlining
                    onTapped: root.openHintSign(hintMarker.sign)
                }
                ToolTip.visible: hintHover.hovered
                ToolTip.text: hintMarker.sign.count > 1
                    ? qsTr("Possibly people: %1").arg(hintMarker.sign.count)
                    : qsTr("Possibly a person, %1%").arg(hintMarker.sign.percent)
            }
        }
    }

    MapItemView {
        id: placeView

        delegate: MapQuickItem {
            id: placeMarker

            required property int index
            required property var modelData

            coordinate: modelData.coordinate
            visible: root.placesVisible
            anchorPoint: Qt.point(placeSign.width / 2, placeSign.height / 2)
            z: 1

            // The item is as small as the sign: the name must not take clicks from the map.
            sourceItem: Item {
                width: placeSign.width
                height: placeSign.height

                MarkerSign {
                    id: placeSign

                    objectName: "placeSign"
                    kind: placeMarker.modelData.kind
                    label: placeMarker.index + 1
                }
                MapLabel {
                    objectName: "placeName"
                    anchors.top: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, 160)
                    text: placeMarker.modelData.name
                    elide: Text.ElideRight
                }
                HoverHandler {
                    id: placeHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    enabled: !root.outlining
                    onTapped: root.placeMarkerClicked(placeMarker.index)
                }
                ToolTip.visible: placeHover.hovered && placeMarker.modelData.note !== ""
                ToolTip.text: placeMarker.modelData.note
            }
        }
    }

    MapQuickItem {
        id: vehicleItem

        coordinate: root.vehicle
        visible: coordinate.isValid
        anchorPoint: Qt.point(15, 15)
        z: 1

        // The map rotates a source item around its corner, so the arrow needs a parent.
        sourceItem: Item {
            objectName: "vehicleArrow"
            opacity: root.vehicleNow.isValid ? 0.6 : 1
            width: 30
            height: 30

            Shape {
                anchors.fill: parent
                rotation: root.headingDeg - root.map.bearing
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    fillColor: "#ffffff"
                    strokeColor: Theme.background
                    strokeWidth: 2
                    startX: 15
                    startY: 2

                    PathLine { x: 25; y: 27 }
                    PathLine { x: 15; y: 21 }
                    PathLine { x: 5; y: 27 }
                    PathLine { x: 15; y: 2 }
                }
            }
        }
    }

    MapQuickItem {
        id: vehicleNowItem

        coordinate: root.vehicleNow
        visible: coordinate.isValid
        anchorPoint: Qt.point(8, 8)
        z: 1

        sourceItem: Row {
            objectName: "vehicleNow"
            spacing: 4

            Rectangle {
                width: 16
                height: 16
                radius: 8
                color: Theme.accent
                border.color: "#ffffff"
                border.width: 2
            }
            Label {
                leftPadding: 4
                rightPadding: 4
                text: Theme.live
                color: Theme.background
                font.pixelSize: Theme.fontSmall
                font.bold: true
                background: Rectangle {
                    radius: 3
                    color: Theme.accent
                }
            }
        }
    }

    Component.onCompleted: {
        // The view is not a Map itself, so its overlays have to be added by hand.
        map.addMapItem(coverageItem)
        map.addMapItem(videoZoneItem)
        map.addMapItem(siteItem)
        map.addMapItem(fenceItem)
        map.addMapItem(frameItem)
        map.addMapItemView(lineView)
        map.addMapItem(routeItem)
        map.addMapItemView(wayView)
        map.addMapItem(homeItem)
        map.addMapItemView(videoTrackView)
        map.addMapItemView(edgeView)
        map.addMapItemView(pieceView)
        map.addMapItem(tailItem)
        map.addMapItemView(markerView)
        map.addMapItemView(hintView)
        map.addMapItemView(placeView)
        map.addMapItemView(routePointView)
        map.addMapItem(vehicleItem)
        map.addMapItem(vehicleNowItem)
        map.addMapItem(placeItem)
    }
}
