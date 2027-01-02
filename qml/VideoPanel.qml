// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia
import GroundSeen.Models
import GroundSeen.Video

// The picture that the camera saw at the time cursor.
Rectangle {
    id: root

    required property FlightReplay flight
    required property FlightVideo video
    required property WatchedVideo watched
    required property CoverageCheck coverage
    required property HintSearch search
    readonly property VideoPlayer player: video.player
    readonly property LiveVideo camera: video.camera
    readonly property bool showsPicture: video.live ? player.pictureSize.width > 0 : player.loaded && video.atCursor
    // There is a flight to line the video up with.
    readonly property bool hasFlight: flight.loaded && !flight.onlyVideo

    // Long rows are divided into two.
    readonly property bool narrow: width < 400

    // Frames and signs over the picture hide a little of it.
    property bool marksVisible: true

    signal closeRequested()
    signal addVideoRequested()
    signal addressRequested()
    signal savePictureRequested()
    signal saveSeriesRequested()
    signal searchRequested()
    signal editingFinished()

    // An enlarged picture moves to this place, each side of the picture is 1.
    function lookAt(place: point) {
        screen.middle = place
    }

    color: Theme.panel

    component PictureButton: Button {
        implicitWidth: implicitContentWidth + leftPadding + rightPadding
        implicitHeight: 28
        padding: 8
        focusPolicy: Qt.TabFocus
        font.pixelSize: Theme.fontSmall
    }

    Dialog {
        id: forgetDialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        title: qsTr("Forget what was watched")
        modal: true
        width: 420
        onClosed: root.editingFinished()

        Label {
            anchors.fill: parent
            text: root.video.names.length > 1
                ? qsTr("The videos will count as not watched. The files themselves stay as they are.")
                : qsTr("The whole video “%1” will count as not watched. The video itself stays as it is.")
                      .arg(root.video.name)
            wrapMode: Text.Wrap
        }

        footer: DialogButtonBox {
            Button {
                objectName: "confirmForgetButton"
                text: root.video.names.length > 1 ? qsTr("Forget this video") : qsTr("Forget")
                enabled: root.watched.part > 0
                opacity: enabled ? 1 : 0.5
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: root.watched.clear()
            }
            Button {
                objectName: "forgetAllButton"
                visible: root.video.names.length > 1
                text: qsTr("Forget all videos")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: root.watched.clearAll()
            }
            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacing
        spacing: Theme.spacing / 2

        GridLayout {
            columnSpacing: Theme.spacing / 2
            rowSpacing: Theme.spacing / 2
            Layout.fillWidth: true

            PanelBox {
                objectName: "videoBox"
                focusPolicy: Qt.TabFocus
                visible: root.video.names.length > 1
                model: root.video.names
                currentIndex: root.video.currentIndex
                onActivated: index => {
                    root.video.currentIndex = index
                    root.editingFinished()
                }
                Layout.fillWidth: true
            }
            Label {
                objectName: "videoName"
                visible: root.video.names.length < 2
                text: root.video.name === "" ? qsTr("Video of the camera") : root.video.name
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
            PictureButton {
                id: watchedButton

                // Rounded so that 0 means really everything.
                readonly property int leftPercent: Math.ceil((1 - root.watched.part) * 100 - 0.5)

                objectName: "notWatchedButton"
                visible: root.player.loaded && root.flight.loaded
                enabled: leftPercent > 0
                Layout.row: root.narrow ? 1 : 0
                Layout.column: root.narrow ? 0 : 1
                text: enabled ? qsTr("Not watched: %1%").arg(leftPercent) : qsTr("All watched")
                onClicked: {
                    root.watched.showNext()
                    root.editingFinished()
                }

                // The same colors as on the time line.
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 3
                    color: Theme.film

                    Rectangle {
                        width: parent.width * root.watched.part
                        height: parent.height
                        color: Theme.accent
                    }
                }
                HoverHandler {
                    id: watchedHover
                }
                ToolTip.visible: watchedHover.hovered
                ToolTip.text: qsTr("Go to the next part that was not played on this screen yet. "
                                   + "Playing faster than 2x does not count.\n"
                                   + "To see these places on the map: Coverage, “Only the video that was watched”.")
            }
            PanelToolButton {
                objectName: "closeVideoButton"
                text: "✕"
                Accessible.name: qsTr("Close")
                Layout.row: 0
                Layout.column: 2
                onClicked: root.closeRequested()
            }
        }

        Rectangle {
            id: screen

            // 1 shows the whole picture.
            property real zoom: 1
            // The place of the picture that should be in the middle of the screen.
            property point middle: Qt.point(0.5, 0.5)
            readonly property real fit: output.sourceRect.width > 0
                ? Math.min(width / output.sourceRect.width, height / output.sourceRect.height) : 0
            readonly property rect picture: {
                const w = output.sourceRect.width * fit * zoom
                const h = output.sourceRect.height * fit * zoom
                return Qt.rect(width / 2 - inside(middle.x, width / w) * w,
                               height / 2 - inside(middle.y, height / h) * h, w, h)
            }

            // There is no empty place next to an enlarged picture.
            function inside(middle: real, visiblePart: real): real {
                return visiblePart >= 1 ? 0.5 : Math.max(visiblePart / 2, Math.min(1 - visiblePart / 2, middle))
            }

            // The place under the mouse stays where it is.
            function zoomBy(factor: real, x: real, y: real) {
                const before = picture
                const place = Qt.point((x - before.x) / before.width, (y - before.y) / before.height)
                zoom = Math.max(1, Math.min(10, zoom * factor))
                middle = Qt.point(place.x + (width / 2 - x) / picture.width, place.y + (height / 2 - y) / picture.height)
            }

            objectName: "videoScreen"
            color: "black"
            clip: true
            Layout.fillWidth: true
            Layout.fillHeight: true

            VideoOutput {
                id: output

                objectName: "videoOutput"
                x: screen.picture.x
                y: screen.picture.y
                width: screen.picture.width
                height: screen.picture.height
                visible: root.showsPicture
                Component.onCompleted: root.player.videoSink = videoSink
            }

            // The selected place. Outside the picture there is nothing to mark.
            Item {
                objectName: "placeMark"
                visible: root.showsPicture && root.marksVisible && root.coverage.placeInPicture
                x: screen.picture.x + root.coverage.picturePlace.x * screen.picture.width
                y: screen.picture.y + root.coverage.picturePlace.y * screen.picture.height

                Rectangle {
                    anchors.centerIn: parent
                    width: 22
                    height: 22
                    radius: 11
                    color: "transparent"
                    border.width: 4
                    border.color: "black"
                    opacity: 0.6
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    radius: 10
                    color: "transparent"
                    border.width: 2
                    border.color: "white"
                }
            }

            Repeater {
                objectName: "hintMarks"
                model: root.search.marks

                Rectangle {
                    id: hintMark

                    required property hintMarkItem modelData

                    // A little larger than the finding, which has to stay visible.
                    x: screen.picture.x + modelData.box.x * screen.picture.width - 4
                    y: screen.picture.y + modelData.box.y * screen.picture.height - 4
                    width: modelData.box.width * screen.picture.width + 8
                    height: modelData.box.height * screen.picture.height + 8
                    visible: root.showsPicture && root.marksVisible
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.hint

                    Label {
                        anchors.bottom: parent.top
                        leftPadding: 3
                        rightPadding: 3
                        text: qsTr("%1%").arg(hintMark.modelData.percent)
                        color: Theme.background
                        font.pixelSize: Theme.fontSmall
                        background: Rectangle {
                            color: Theme.hint
                        }
                    }
                }
            }

            MouseArea {
                objectName: "pictureArea"
                x: screen.picture.x
                y: screen.picture.y
                width: screen.picture.width
                height: screen.picture.height
                visible: root.showsPicture
                cursorShape: dragged ? Qt.ClosedHandCursor : Qt.CrossCursor

                property point start
                property point startMiddle
                property bool dragged: false

                onPressed: mouse => {
                    dragged = false
                    start = mapToItem(screen, mouse.x, mouse.y)
                    // Where it really is: the wanted place may be too close to the edge.
                    startMiddle = Qt.point((screen.width / 2 - x) / width, (screen.height / 2 - y) / height)
                }
                onPositionChanged: mouse => {
                    const now = mapToItem(screen, mouse.x, mouse.y)
                    if (screen.zoom > 1 && Math.hypot(now.x - start.x, now.y - start.y) > 6)
                        dragged = true
                    if (dragged)
                        screen.middle = Qt.point(startMiddle.x - (now.x - start.x) / width,
                                                 startMiddle.y - (now.y - start.y) / height)
                }
                onReleased: Qt.callLater(() => { dragged = false })
                onWheel: wheel => {
                    const point = mapToItem(screen, wheel.x, wheel.y)
                    screen.zoomBy(Math.pow(1.25, wheel.angleDelta.y / 120), point.x, point.y)
                }
                onClicked: mouse => {
                    if (dragged)
                        return
                    root.editingFinished()
                    const place = root.coverage.coordinateAt(Qt.point(mouse.x / width, mouse.y / height))
                    if (place.isValid)
                        root.coverage.selectPlace(place)
                }
            }

            Label {
                objectName: "liveSign"
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 6
                visible: root.showsPicture && root.video.live && !root.camera.frozen
                padding: 4
                text: Theme.live
                color: Theme.background
                font.pixelSize: Theme.fontSmall
                background: Rectangle {
                    color: Theme.accent
                    radius: 3
                }
            }

            // An old picture must not look like a new one.
            Rectangle {
                objectName: "frozenNote"
                anchors.fill: parent
                visible: root.showsPicture && root.video.live && root.camera.frozen
                color: "#b0000000"

                Label {
                    anchors.centerIn: parent
                    width: parent.width - 2 * Theme.spacing
                    text: root.camera.errorText === "" ? qsTr("The picture stands still: the camera sends nothing.")
                        : qsTr("The picture stands still. %1").arg(root.camera.errorText)
                    color: Theme.warning
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
            }

            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 6
                visible: root.showsPicture
                spacing: 4

                PictureButton {
                    objectName: "marksButton"
                    text: root.marksVisible ? qsTr("Hide marks") : qsTr("Show marks")
                    onClicked: root.marksVisible = !root.marksVisible
                }
                PictureButton {
                    objectName: "zoomOutButton"
                    enabled: screen.zoom > 1
                    opacity: enabled ? 1 : 0.5
                    text: "−"
                    Accessible.name: qsTr("Smaller")
                    onClicked: screen.zoomBy(1 / 1.5, screen.width / 2, screen.height / 2)
                }
                PictureButton {
                    id: wholePictureButton

                    objectName: "wholePictureButton"
                    visible: screen.zoom > 1
                    text: qsTr("%1%").arg(Math.round(screen.zoom * 100))
                    onClicked: screen.zoom = 1

                    HoverHandler {
                        id: wholePictureHover
                    }
                    ToolTip.visible: wholePictureHover.hovered
                    ToolTip.text: qsTr("Show the whole picture")
                }
                PictureButton {
                    id: zoomInButton

                    objectName: "zoomInButton"
                    text: "+"
                    Accessible.name: qsTr("Larger")
                    onClicked: screen.zoomBy(1.5, screen.width / 2, screen.height / 2)

                    HoverHandler {
                        id: zoomInHover
                    }
                    ToolTip.visible: zoomInHover.hovered
                    ToolTip.text: qsTr("The wheel enlarges the picture under the mouse, dragging moves it")
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.spacing
                visible: !root.showsPicture
                spacing: Theme.spacing

                Label {
                    objectName: "videoStatus"
                    text: root.camera.active && (root.video.name === "" || root.video.live) ? root.cameraText()
                        : root.video.reading ? qsTr("Reading the video, %1%").arg(Math.floor(root.video.progress * 100))
                        : root.video.errorText !== "" ? root.video.errorText
                        : qsTr("The video has no picture for this moment. It covers %1 – %2.")
                              .arg(Theme.clock(root.video.startS)).arg(Theme.clock(root.video.endS))
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                PanelButton {
                    objectName: "goToVideoButton"
                    visible: root.player.loaded && root.video.startS < root.flight.durationS && root.video.endS > 0
                    text: qsTr("Go to the video")
                    onClicked: root.flight.seek(root.video.startS)
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }

        PanelNote {
            objectName: "alignmentNote"
            visible: root.player.loaded && root.hasFlight
            text: {
                switch (root.video.alignment) {
                case FlightVideo.FromTelemetry:
                    return qsTr("Lined up with the flight by the telemetry of the video.")
                case FlightVideo.FromFile:
                    return qsTr("Lined up by the time in the file. Cameras are often wrong by seconds: "
                                + "compare a turn or the takeoff and correct the start.")
                case FlightVideo.FromArrival:
                    return qsTr("Lined up by the time when the video came. The camera and the radio need a part of a "
                                + "second for it: compare a turn and correct the start.")
                case FlightVideo.ByHand:
                    return qsTr("The start was set by hand.")
                default:
                    return qsTr("The file does not say when it was filmed. Set the start: "
                                + "compare a turn or the takeoff with the map.")
                }
            }
        }
        PanelNote {
            objectName: "cameraProblem"
            visible: root.camera.state === LiveVideo.Playing && text !== ""
            text: root.camera.errorText
            color: Theme.warning
        }
        GridLayout {
            visible: root.player.loaded && root.hasFlight
            columns: root.narrow ? 2 : 3
            columnSpacing: Theme.spacing
            rowSpacing: Theme.spacing / 2

            Label {
                text: qsTr("Start of the video, s")
                Layout.columnSpan: root.narrow ? 2 : 1
            }
            PanelNumber {
                objectName: "videoStartBox"
                onFinished: root.editingFinished()
                // Tenths of a second. Later than this nobody films one flight.
                from: -864000
                to: 864000
                value: Math.round(root.video.startS * 10)
                locale: Qt.locale(Theme.decimalMark === "," ? "ru" : "en")
                textFromValue: value => Theme.number(value / 10, 1)
                valueFromText: text => Math.round(Number(text.replace(",", ".")) * 10)
                validator: RegularExpressionValidator {
                    regularExpression: /-?\d{1,5}([.,]\d?)?/
                }
                onValueModified: root.video.startS = value / 10
                Layout.maximumWidth: 150
            }
            PanelButton {
                objectName: "alignAgainButton"
                visible: root.video.alignment === FlightVideo.ByHand
                text: qsTr("Reset")
                onClicked: root.video.alignAgain()
            }
        }
        ActionRow {
            Layout.fillWidth: true
            onMenuClosed: {
                if (!forgetDialog.visible)
                    root.editingFinished()
            }
            actions: [
                RowAction {
                    name: "savePicture"
                    offered: root.player.loaded && root.flight.loaded
                    enabled: root.showsPicture
                    text: qsTr("Save picture…")
                    onTriggered: root.savePictureRequested()
                },
                RowAction {
                    name: "people"
                    offered: root.player.loaded && root.search.available
                    text: qsTr("Search for people…")
                    onTriggered: root.searchRequested()
                },
                RowAction {
                    name: "address"
                    offered: root.flight.live
                    text: qsTr("Camera…")
                    onTriggered: root.addressRequested()
                },
                RowAction {
                    name: "addVideo"
                    offered: root.flight.loaded
                    text: qsTr("Add video…")
                    onTriggered: root.addVideoRequested()
                },
                RowAction {
                    name: "saveSeries"
                    offered: root.flight.loaded
                    enabled: root.player.loaded && root.hasFlight
                    text: qsTr("Pictures for a map…")
                    onTriggered: root.saveSeriesRequested()
                },
                RowAction {
                    name: "forgetWatched"
                    offered: root.flight.loaded
                    enabled: root.watched.any
                    text: qsTr("Forget what was watched…")
                    onTriggered: forgetDialog.open()
                },
                RowAction {
                    name: "removeVideo"
                    offered: root.flight.loaded
                    enabled: !root.video.own && !root.video.recording && root.video.name !== ""
                    text: qsTr("Remove the video from the flight")
                    onTriggered: root.video.close()
                }
            ]
        }
    }

    function cameraText(): string {
        if (root.camera.state === LiveVideo.Waiting)
            return qsTr("%1 Trying again…").arg(root.camera.errorText)
        return qsTr("Connecting to the camera…")
    }
}
