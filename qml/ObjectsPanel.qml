// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import GroundSeen.Models

// What the user marked on the ground: places, lines and areas. The way of the drone is in the plan.
ScrollView {
    id: root

    required property FlightNotes notes
    required property FlightPlan plan
    required property HintSearch search
    property bool hasVideo: false
    property bool placesKnown: true
    // A place belongs to a moment of a flight, a line does not.
    required property bool hasFlight

    signal hintSelected(int index)
    signal modelRequested()
    signal markerRequested()
    signal markerSelected(int index)
    signal markerEditRequested(int index)
    signal lineRequested()
    signal areaRequested()
    signal lineSelected(int index)
    signal routeAlongRequested(var path)
    signal routeOverRequested(var corners)
    signal siteChosen(var corners)
    // The user has pressed Enter in a field.
    signal editingFinished()

    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical: PanelScrollBar {
        parent: root
        x: root.width - width
        height: root.height
    }

    component DrawButton: PanelButton {
        Layout.fillWidth: true
    }

    // A menu leaves no empty row for an action that does not fit the object.
    component ObjectAction: MenuItem {
        height: visible ? implicitHeight : 0
    }

    // The same for everything on the map: the sign, the name, some words about it and a menu. A
    // click shows it on the map.
    component ObjectRow: ItemDelegate {
        id: objectRow

        property alias sign: signPlace.data
        property string details
        property Menu actions

        leftPadding: 0
        rightPadding: 0
        topPadding: Theme.spacing / 3
        bottomPadding: Theme.spacing / 3
        focusPolicy: Qt.TabFocus
        Layout.fillWidth: true

        background: Rectangle {
            radius: 3
            color: objectRow.hovered || objectRow.visualFocus ? Theme.panelRaised : "transparent"
        }
        contentItem: RowLayout {
            spacing: Theme.spacing / 2

            Item {
                id: signPlace

                implicitWidth: Math.max(24, childrenRect.width)
                implicitHeight: 22
                Layout.alignment: Qt.AlignTop
            }
            ColumnLayout {
                spacing: 2

                Label {
                    text: objectRow.text
                    textFormat: Text.PlainText
                    font.pixelSize: Theme.fontNormal
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label {
                    text: objectRow.details
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            PanelToolButton {
                id: actionsButton

                objectName: "actionsButton"
                text: "⋮"
                Accessible.name: qsTr("More")
                onClicked: objectRow.actions.popup(actionsButton, 0, height)
                Layout.alignment: Qt.AlignTop
            }
        }
    }

    NameDialog {
        id: nameDialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        onRenamed: (lineIndex, name) => root.plan.renameLine(lineIndex, name)
        onClosed: root.editingFinished()
    }

    ColumnLayout {
        x: Theme.spacing / 2
        y: Theme.spacing / 2
        width: root.availableWidth - Theme.spacing
        spacing: Theme.spacing / 2

        HintsGroup {
            objectName: "hintsGroup"
            visible: root.search.available && root.hasVideo
            search: root.search
            placesKnown: root.placesKnown
            onHintSelected: index => root.hintSelected(index)
            onModelRequested: root.modelRequested()
        }

        PanelGroup {
            title: qsTr("Draw on the map")

            RowLayout {
                spacing: Theme.spacing / 2

                DrawButton {
                    objectName: "drawMarkerButton"
                    enabled: root.hasFlight
                    text: qsTr("Marker")
                    onClicked: root.markerRequested()
                }
                DrawButton {
                    objectName: "drawLineButton"
                    text: qsTr("Line")
                    onClicked: root.lineRequested()
                }
                DrawButton {
                    objectName: "drawAreaButton"
                    text: qsTr("Area")
                    onClicked: root.areaRequested()
                }
            }
            PanelNote {
                text: qsTr("Roads, pipelines, fields and everything worth remembering. The drone does not fly along "
                           + "them until you make a route.")
            }
        }

        PanelGroup {
            objectName: "markersGroup"
            title: qsTr("Markers of this flight")
            foldable: true
            summary: markerList.count > 0 ? qsTr("Markers: %1").arg(markerList.count) : ""

            PanelNote {
                visible: markerList.count === 0
                text: root.hasFlight ? qsTr("Click a place on the map to add a marker.")
                                     : qsTr("Markers belong to a flight. Open a log first.")
            }
            Repeater {
                id: markerList

                objectName: "markerList"
                model: root.notes.markers

                delegate: ObjectRow {
                    id: markerRow

                    required property int index
                    required property markerItem modelData

                    text: modelData.name || qsTr("Marker")
                    details: Theme.clock(modelData.timeS) + (modelData.note !== "" ? " · " + modelData.note : "")
                    onClicked: root.markerSelected(index)

                    sign: MarkerSign {
                        kind: markerRow.modelData.kind
                        label: markerRow.index + 1
                    }
                    actions: Menu {
                        width: 260

                        ObjectAction {
                            objectName: "editMarkerItem"
                            text: qsTr("Name and note…")
                            onTriggered: root.markerEditRequested(markerRow.index)
                        }
                        ObjectAction {
                            objectName: "deleteMarkerItem"
                            text: qsTr("Delete")
                            onTriggered: root.notes.removeMarker(markerRow.index)
                        }
                    }
                }
            }
        }

        PanelGroup {
            objectName: "linesGroup"
            title: qsTr("Lines and areas")
            foldable: true
            summary: lineList.count > 0 ? qsTr("Lines and areas: %1").arg(lineList.count) : ""

            PanelNote {
                visible: lineList.count === 0
                text: qsTr("Nothing is drawn yet.")
            }
            Repeater {
                id: lineList

                objectName: "lineList"
                model: root.plan.lines.length

                delegate: ObjectRow {
                    id: lineRow

                    required property int index
                    readonly property planLineItem line: root.plan.lines[index] ?? emptyLine
                    property planLineItem emptyLine

                    text: line.name || (line.closed ? qsTr("Area") : qsTr("Line"))
                    details: line.closed ? qsTr("Area, %1").arg(Theme.area(line.areaM2))
                                         : qsTr("Line, %1").arg(Theme.distance(line.lengthM))
                    onClicked: root.lineSelected(index)

                    sign: Rectangle {
                        y: lineRow.line.closed ? 2 : 8
                        width: 20
                        height: lineRow.line.closed ? 16 : 4
                        color: lineRow.line.closed ? "transparent" : Theme.line
                        border.color: Theme.line
                        border.width: 3
                    }
                    actions: Menu {
                        width: 260

                        ObjectAction {
                            objectName: "renameLineItem"
                            text: qsTr("Rename…")
                            onTriggered: nameDialog.rename(lineRow.index, lineRow.line.name)
                        }
                        ObjectAction {
                            objectName: "routeAlongItem"
                            visible: !lineRow.line.closed
                            text: qsTr("Make a route along the line…")
                            onTriggered: root.routeAlongRequested(lineRow.line.path)
                        }
                        ObjectAction {
                            objectName: "routeOverItem"
                            visible: lineRow.line.closed
                            text: qsTr("Make a route over the area…")
                            onTriggered: root.routeOverRequested(lineRow.line.path)
                        }
                        ObjectAction {
                            visible: lineRow.line.closed
                            text: qsTr("Use as the fence")
                            onTriggered: root.plan.fence = lineRow.line.path
                        }
                        ObjectAction {
                            objectName: "useAsSiteItem"
                            visible: lineRow.line.closed && root.hasFlight
                            text: qsTr("Use as the survey area")
                            onTriggered: root.siteChosen(lineRow.line.path)
                        }
                        ObjectAction {
                            objectName: "closeLineItem"
                            visible: !lineRow.line.closed && lineRow.line.path.length > 2
                            text: qsTr("Turn into an area")
                            onTriggered: root.plan.closeLine(lineRow.index)
                        }
                        ObjectAction {
                            objectName: "deleteLineItem"
                            text: qsTr("Delete")
                            onTriggered: root.plan.removeLine(lineRow.index)
                        }
                    }
                }
            }
        }
    }
}
