// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtLocation

// A picture that covers an area of the map, with north at the top.
MapQuickItem {
    id: root

    property alias image: item.image
    // Width of the picture. The coordinate is its north-western corner.
    property real longitudeSpanDeg: 1

    // The zoom level where one pixel of the picture is one pixel of the map:
    // at level 0 the whole Earth is 256 pixels wide.
    zoomLevel: Math.log2(Math.max(item.implicitWidth, 1) * 360 / 256 / longitudeSpanDeg)

    sourceItem: ImageItem {
        id: item
    }
}
