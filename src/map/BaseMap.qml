// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Effects
import QtLocation
import QtPositioning

// Two maps on top of each other: one draws the tiles, the other one is transparent, handles
// the mouse and holds everything that is added to the map. The background can be dimmed
// without changing the colors of the data.
MapView {
    id: root

    readonly property string defaultTileUrl: "https://tile.openstreetmap.org/{z}/{x}/{y}.png"
    readonly property string defaultAttribution:
        "© <a href='https://www.openstreetmap.org/copyright'>OpenStreetMap</a> contributors"

    property string tileUrl: defaultTileUrl
    property string attribution: defaultAttribution
    // The corner at the bottom right that must stay free.
    readonly property size attributionSize: Qt.size(notice.width, notice.height)
    property int maximumTileZoom: 19

    // From -1 to 1, 0 changes nothing.
    property real backgroundBrightness: 0
    property real backgroundContrast: 0
    property real backgroundSaturation: 0

    signal clicked(var coordinate)
    // The user moved the map by hand.
    signal dragged()

    clip: true

    function pluginUrl(url: string): string {
        const template = url.replace("{z}", "%z").replace("{x}", "%x").replace("{y}", "%y")
        // The plugin adds its own path to an address without this ending. The part after
        // the number sign never leaves the computer.
        return template.endsWith(".png") ? template : template + "#.png"
    }

    // The plugin names cached tiles by their place only, so each server needs its own folder.
    function cacheFolder(url: string): string {
        const location = StandardPaths.writableLocation(StandardPaths.GenericCacheLocation).toString()
        const path = decodeURIComponent(location.replace(Qt.platform.os === "windows" ? "file:///" : "file://", ""))
        return path + "/" + Application.name + "/tiles/" + Qt.md5(url)
    }

    function reloadBackground() {
        background.active = false
        background.active = true
    }

    onTileUrlChanged: reloadBackground()

    map.plugin: Plugin {
        name: "itemsoverlay"
    }
    map.color: "transparent"
    maximumZoomLevel: root.maximumTileZoom

    // Only watches: the map itself still gets the movement.
    PointHandler {
        acceptedButtons: Qt.LeftButton
        onTranslationChanged: {
            if (active && Math.hypot(translation.x, translation.y) > 10)
                root.dragged()
        }
    }

    TapHandler {
        onTapped: eventPoint => root.clicked(root.map.toCoordinate(eventPoint.position, false))
    }

    Loader {
        id: background

        anchors.fill: parent
        z: -1

        sourceComponent: Map {
            center: root.map.center
            zoomLevel: root.map.zoomLevel
            bearing: root.map.bearing
            tilt: root.map.tilt
            copyrightsVisible: false // shown below, above the data

            plugin: Plugin {
                name: "osm"

                // The tile server requires a user agent that identifies the application.
                PluginParameter {
                    name: "osm.useragent"
                    value: Application.name + "/" + Application.version
                }
                PluginParameter {
                    name: "osm.mapping.custom.host"
                    value: root.pluginUrl(root.tileUrl)
                }
                PluginParameter {
                    name: "osm.mapping.cache.directory"
                    value: root.cacheFolder(root.tileUrl)
                }
                // Skip Qt's own provider list: we only use the server above.
                PluginParameter {
                    name: "osm.mapping.providersrepository.disabled"
                    value: true
                }
                // The tile server forbids loading tiles the user is not looking at.
                PluginParameter {
                    name: "osm.mapping.prefetching_style"
                    value: "NoPrefetching"
                }
            }

            layer.enabled: root.backgroundBrightness !== 0 || root.backgroundContrast !== 0
                || root.backgroundSaturation !== 0
            layer.effect: MultiEffect {
                brightness: root.backgroundBrightness
                contrast: root.backgroundContrast
                saturation: root.backgroundSaturation
            }

            Component.onCompleted: {
                for (const mapType of supportedMapTypes) {
                    if (mapType.style === MapType.CustomMap)
                        activeMapType = mapType
                }
            }
        }
    }

    // The notice of the map plugin follows only the map it belongs to, which is behind.
    Rectangle {
        id: notice

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: attributionText.width + 8
        height: attributionText.height + 4
        visible: root.attribution !== ""
        color: "#ccffffff"

        Text {
            id: attributionText

            objectName: "attribution"
            anchors.centerIn: parent
            text: root.attribution
            textFormat: Text.StyledText
            font.pixelSize: 11
            color: "#202020"
            linkColor: "#1769c4"
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
    }
}
