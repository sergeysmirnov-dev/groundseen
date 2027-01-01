// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Dialog {
    id: root

    component Paragraph: Label {
        textFormat: Text.StyledText
        linkColor: Theme.accent
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        onLinkActivated: link => Qt.openUrlExternally(link)

        HoverHandler {
            enabled: parent.hoveredLink !== ""
            cursorShape: Qt.PointingHandCursor
        }
    }

    function link(address: string, text: string): string {
        return `<a href="${address}">${text}</a>`
    }

    width: 480
    title: qsTr("About %1").arg(Application.name)
    modal: true
    standardButtons: Dialog.Close

    ColumnLayout {
        width: parent.width
        spacing: Theme.spacing

        Label {
            objectName: "versionLabel"
            text: `${Application.name} ${Application.version}`
            font.pixelSize: Theme.fontLarge
        }
        Paragraph {
            text: qsTr("Review of civil drone flights: what was filmed, in how much detail, what was missed and what went wrong.")
        }
        Paragraph {
            text: qsTr("Demo project, civil use only. Not tested with a real aircraft. If you connect one, you do so at your own risk: the author is not liable for crashes, damage or injury.")
            color: Theme.warning
        }
        Paragraph {
            objectName: "licenseText"
            text: "© 2026 Sergey Smirnov. "
                  + qsTr("Free software under the %1, version 3 or later. You may share and change it under the same license. It comes with no warranty.")
                    .arg(root.link("https://www.gnu.org/licenses/gpl-3.0.html", "GNU GPL"))
        }
        Paragraph {
            text: qsTr("Source code: %1").arg(root.link("https://github.com/sergeysmirnov-dev/groundseen",
                                                        "github.com/sergeysmirnov-dev/groundseen"))
        }
        Paragraph {
            text: qsTr("Uses %1 under the LGPLv3, %2 under the MIT license and %3 icons under the ISC license. Map data © %4.")
                    .arg(root.link("https://www.qt.io", "Qt"))
                    .arg(root.link("https://mavlink.io", "MAVLink"))
                    .arg(root.link("https://lucide.dev", "Lucide"))
                    .arg(root.link("https://www.openstreetmap.org/copyright", "OpenStreetMap contributors"))
            color: Theme.textMuted
        }
        Paragraph {
            text: qsTr("Ground heights: %1. Europe: produced using Copernicus data and information funded by the European Union, EU-DEM layers. Other places: U.S. Geological Survey (SRTM, 3DEP, GMTED2010) and national sources.")
                    .arg(root.link("https://github.com/tilezen/joerd/blob/master/docs/attribution.md", "Terrain Tiles"))
            color: Theme.textMuted
        }
        Paragraph {
            text: qsTr("Video is decoded by %1 (LGPL 2.1 or later). People are searched with %2 (MIT) and the model %3 (Apache 2.0).")
                    .arg(root.link("https://ffmpeg.org", "FFmpeg"))
                    .arg(root.link("https://onnxruntime.ai", "ONNX Runtime"))
                    .arg(root.link("https://github.com/roboflow/rf-detr", "RF-DETR"))
            color: Theme.textMuted
        }
    }
}
