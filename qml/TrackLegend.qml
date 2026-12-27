// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// What the colors of the track mean.
Pane {
    id: root

    property alias legend: rows.model
    property alias title: titleLabel.text

    padding: Theme.spacing / 2

    ColumnLayout {
        spacing: 2

        Label {
            id: titleLabel

            color: Theme.textMuted
            font.pixelSize: Theme.fontSmall
        }
        Repeater {
            id: rows

            delegate: RowLayout {
                id: row

                required property legendItem modelData

                spacing: Theme.spacing / 2

                Rectangle {
                    implicitWidth: 18
                    implicitHeight: 5
                    color: row.modelData.color
                }
                Label {
                    text: row.modelData.text
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
    }
}
