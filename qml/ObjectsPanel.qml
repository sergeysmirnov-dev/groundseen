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
    // A place belongs to a moment of a flight, a line does not.
    required property bool hasFlight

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

    component DrawButton: Button {
        focusPolicy: Qt.TabFocus
        opacity: enabled ? 1 : 0.5
        Layout.fillWidth: true
    }

    // A menu leaves no empty row for an action that does not fit the object.
    component ObjectAction: MenuItem {
        height: visible ? implicitHeight : 0
    }

    ColumnLayout {
        x: Theme.spacing
        width: root.availableWidth - 2 * Theme.spacing
        spacing: Theme.spacing / 2

        PanelHeading {
            text: qsTr("Draw on the map")
        }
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
            text: qsTr("Roads, pipelines, fields and everything worth remembering. The drone does not fly along them "
                       + "until you make a route.")
        }

        PanelHeading {
            text: qsTr("Markers of this flight")
        }
        PanelNote {
            visible: markerList.count === 0
            text: root.hasFlight ? qsTr("Click a place on the map to add a marker.")
                                 : qsTr("Markers belong to a flight. Open a log first.")
        }
        Repeater {
            id: markerList

            objectName: "markerList"
            model: root.notes.markers

            delegate: ItemDelegate {
                id: markerRow

                required property int index
                required property markerItem modelData

                leftPadding: 0
                rightPadding: 0
                topPadding: Theme.spacing / 2
                bottomPadding: Theme.spacing / 2
                focusPolicy: Qt.TabFocus
                onClicked: root.markerSelected(index)
                Layout.fillWidth: true

                background: Rectangle {
                    color: markerRow.hovered || markerRow.visualFocus ? Theme.panelRaised : "transparent"
                }
                contentItem: RowLayout {
                    spacing: Theme.spacing

                    ColumnLayout {
                        spacing: 2
                        Layout.alignment: Qt.AlignTop

                        Label {
                            text: (markerRow.index + 1) + ". " + (markerRow.modelData.name || qsTr("Marker"))
                            textFormat: Text.PlainText
                            font.pixelSize: Theme.fontNormal
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        Label {
                            visible: text !== ""
                            text: markerRow.modelData.note
                            maximumLineCount: 4
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }
                    Label {
                        text: Theme.clock(markerRow.modelData.timeS)
                        color: Theme.textMuted
                        Layout.alignment: Qt.AlignTop
                    }
                    ToolButton {
                        objectName: "editMarkerButton"
                        focusPolicy: Qt.TabFocus
                        text: "✎"
                        Accessible.name: qsTr("Edit")
                        onClicked: root.markerEditRequested(markerRow.index)
                        Layout.alignment: Qt.AlignTop
                    }
                }
            }
        }

        PanelHeading {
            text: qsTr("Lines and areas")
        }
        PanelNote {
            visible: lineList.count === 0
            text: qsTr("Nothing is drawn yet.")
        }
        Repeater {
            id: lineList

            objectName: "lineList"
            model: root.plan.lines.length

            delegate: RowLayout {
                id: lineRow

                required property int index
                readonly property planLineItem line: root.plan.lines[index] ?? emptyLine
                property planLineItem emptyLine

                // Typing breaks a binding, so the text is set again when the line changes.
                onLineChanged: nameField.text = line.name
                spacing: Theme.spacing / 2

                TextField {
                    id: nameField

                    objectName: "lineNameField"
                    placeholderText: lineRow.line.closed ? qsTr("Area") : qsTr("Line")
                    onEditingFinished: root.plan.renameLine(lineRow.index, text)
                    onAccepted: root.editingFinished()
                    Layout.fillWidth: true
                }
                Label {
                    text: Theme.distance(lineRow.line.lengthM)
                    color: Theme.textMuted
                }
                ToolButton {
                    id: lineMenuButton

                    objectName: "lineMenuButton"
                    focusPolicy: Qt.TabFocus
                    text: "⋮"
                    Accessible.name: qsTr("More")
                    onClicked: lineMenu.open()

                    Menu {
                        id: lineMenu

                        y: lineMenuButton.height
                        width: 260

                        ObjectAction {
                            text: qsTr("Show on the map")
                            onTriggered: root.lineSelected(lineRow.index)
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
                            visible: lineRow.line.closed && root.hasFlight
                            text: qsTr("Use as the site to check")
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
