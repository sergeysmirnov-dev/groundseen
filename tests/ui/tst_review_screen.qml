// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtPositioning
import QtTest
import GroundSeen
import GroundSeen.Models

Item {
    width: 1280
    height: 800
    palette: Theme.controls

    FlightReplay {
        id: replay
    }

    FlightNotes {
        id: flightNotes

        flight: replay
    }

    CoverageCheck {
        id: coverageCheck

        notes: flightNotes
    }

    MapOptions {
        id: options
    }

    FlightPlan {
        id: flightPlan

        heightLimitM: replay.altitudeLimitM
        start: replay.routeStart
        home: replay.takeoffCoordinate
    }

    LiveLink {
        id: liveLink

        flight: replay
    }

    Language {
        id: speech

        code: "en"
    }

    ReviewScreen {
        id: screen

        anchors.fill: parent
        flight: replay
        coverage: coverageCheck
        plan: flightPlan
        link: liveLink
        mapOptions: options
        language: speech
    }

    Component {
        id: newCoveragePanel

        CoveragePanel {
            flight: replay
            coverage: coverageCheck
        }
    }

    Window {
        id: otherWindow

        transientParent: null
        width: 100
        height: 100
    }

    TestCase {
        name: "ReviewScreen"
        when: windowShown

        function init() {
            failOnWarning(/QPainterPath|TypeError|ReferenceError|Unable to assign/)
            replay.finishLive() // left by a failed test
            const video = findChild(screen, "videoPanel").video
            while (video.names.length > 0 && !video.own)
                video.close()
            replay.open(Qt.resolvedUrl("../data/survey_flight.tlog"))
            tryCompare(replay, "loading", false)
            verify(replay.loaded)
            replay.playbackSpeed = 1
            flightNotes.site = []
            flightNotes.addedFlights = []
            flightPlan.clearRoute()
            flightPlan.fence = []
            flightPlan.heightM = 40
            while (flightPlan.lines.length > 0)
                flightPlan.removeLine(0)
            while (flightNotes.markers.length > 0)
                flightNotes.removeMarker(0)
            coverageCheck.clearPlace()
            options.trackColorBy = TrackColors.OneColor
            options.coverageVisible = true
            options.tileUrl = ""
            speech.code = "en"
            mouseClick(screen, 2, 2) // closes a dialog of the test before
            openTab("eventsTab")
            tryCompare(coverageCheck, "busy", false)
            screen.forceActiveFocus()
        }

        function test_liveFlight() {
            const map = findChild(screen, "flightMap")
            const statusText = findChild(screen, "statusText")
            drone.startFlight(replay)
            verify(statusText.visible)
            verify(statusText.text.startsWith("Waiting"))
            verify(findChild(screen, "liveSign").visible)
            drone.flyUntil(replay, 60)
            verify(!statusText.visible)
            compare(findChild(screen, "playButton").text, "Pause")
            fuzzyCompare(map.map.center.latitude, replay.coordinate.latitude, 1e-9)
            verify(map.map.zoomLevel <= 18) // the first metre of the flight does not fill the map

            // Looking around stops the map but not the flight.
            const follow = findChild(screen, "followButton")
            const now = findChild(screen, "nowButton")
            verify(!follow.visible)
            verify(!now.visible)
            verify(findChild(screen, "liveMark").visible)
            const past = findChild(screen, "pastReadout")
            const droneNow = map.map.mapItems.find(item => item.sourceItem?.objectName === "vehicleNow")
            verify(!past.visible)
            verify(!droneNow.visible)
            mouseDrag(map, 400, 200, 120, 60)
            tryVerify(() => follow.visible)
            const center = copyOf(map.map.center)
            drone.flyUntil(replay, 62)
            compare(map.map.center, center)
            compare(replay.positionS, 62)
            mouseClick(follow)
            drone.flyUntil(replay, 63)
            fuzzyCompare(map.map.center.latitude, replay.coordinate.latitude, 1e-9)

            // Looking back in time.
            const charts = findChild(screen, "seekArea")
            const chartsY = charts.mapToItem(screen, 0, 0).y
            clickItem("seekArea")
            verify(!replay.following)
            verify(now.visible)
            waitForRendering(screen)
            compare(charts.mapToItem(screen, 0, 0).y, chartsY) // the charts do not jump
            compare(findChild(screen, "playButton").text, "Play")
            verify(past.visible) // the readouts are not the present ones
            verify(droneNow.visible)
            const place = copyOf(droneNow.coordinate)
            drone.flyUntil(replay, 70)
            verify(droneNow.coordinate.distanceTo(place) > 5)
            mouseClick(now)
            verify(replay.following)
            verify(!now.visible)
            verify(!past.visible)
            verify(!droneNow.visible)

            // A warning waits for the operator.
            const strip = findChild(screen, "alertStrip")
            verify(!strip.visible)
            drone.flyUntil(replay, 270)
            verify(strip.visible)
            clickItem("closeAlertsButton")
            verify(!strip.visible)

            replay.finishLive()
            verify(!findChild(screen, "liveSign").visible)
            verify(!findChild(screen, "liveMark").visible)
            verify(replay.loaded)
        }

        // An item that is made anew is not on the map for a moment.
        function test_signsStayDuringALiveFlight() {
            const map = findChild(screen, "flightMap")
            const signs = () => map.map.mapItems.filter(item => item.visible && item.sourceItem?.warning !== undefined)
            drone.startFlight(replay)
            drone.flyUntil(replay, 200)
            const count = replay.events.length
            verify(count > 0)
            tryVerify(() => signs().length === count)
            const before = signs()
            drone.flyUntil(replay, 300)
            verify(replay.events.length > count)
            tryVerify(() => signs().length === replay.events.length)
            verify(before.every(sign => signs().includes(sign)))
            replay.finishLive()
        }

        function test_routeIsMovedOnlyWithItsTab() {
            const map = findChild(screen, "flightMap")
            const points = [mapPoint(-100, 0), mapPoint(0, 50), mapPoint(100, 0)]
            flightPlan.routePath = points.map(point => map.map.toCoordinate(point, false))
            const middle = copyOf(flightPlan.route[1].coordinate)
            const dragMiddle = () => {
                tryVerify(() => map.map.mapItems.filter(item => item.visible && item.sourceItem?.objectName === "routePointSign").length === 3)
                waitForRendering(map)
                const from = map.map.fromCoordinate(flightPlan.route[1].coordinate, false)
                mouseDrag(map, from.x, from.y, 0, -30)
            }
            dragMiddle()
            compare(flightPlan.route[1].coordinate, middle)
            // The map went instead and still slides.
            wait(1000)
            map.showPath(flightPlan.routePath)
            openTab("planTab")
            dragMiddle()
            tryVerify(() => flightPlan.route[1].coordinate.distanceTo(middle) > 5)
        }

        function test_playButton() {
            mouseClick(findChild(screen, "playButton"))
            verify(replay.playing)
            tryVerify(() => replay.positionS > 0.3)
            mouseClick(findChild(screen, "playButton"))
            verify(!replay.playing)
            const stoppedS = replay.positionS
            wait(100)
            compare(replay.positionS, stoppedS)
        }

        function test_speedBox() {
            const box = findChild(screen, "speedBox")
            mouseClick(box)
            tryVerify(() => box.popup.opened)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            compare(replay.playbackSpeed, 5)
            tryVerify(() => !box.popup.visible)
            keyClick(Qt.Key_Space)
            verify(replay.playing)
        }

        function test_currentRowOfListIsReadable() {
            const box = findChild(screen, "speedBox")
            mouseClick(box)
            tryVerify(() => box.popup.opened)
            const row = box.popup.contentItem.itemAtIndex(box.currentIndex)
            verify(row.highlighted)
            verify(row.contentItem.color.hslLightness - row.background.color.hslLightness > 0.5)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !box.popup.visible)
        }

        function test_languageIsSwitched() {
            const eventTitle = replay.events[0].title
            const phaseName = replay.phases[0].name
            const flightTitle = replay.title
            coverageCheck.imageWidthPx = 1000
            for (const item of ["russianItem", "englishItem"]) {
                mouseClick(findChild(screen, "menuButton"))
                tryVerify(() => findChild(screen.Overlay.overlay, item)?.width > 0)
                mouseClick(findChild(screen.Overlay.overlay, item))
                const russian = item === "russianItem"
                compare(speech.code, russian ? "ru" : "en")
                compare(findChild(screen, "mapButton").text, russian ? "Карта…" : "Map…")
                compare(findChild(screen, "detailBox").displayText, russian ? "5,0" : "5.0")
                compare(findChild(screen, "sizeBox").editText, "1000 x 2160")
                compare(replay.events[0].title === eventTitle, !russian)
                compare(replay.phases[0].name === phaseName, !russian)
                compare(replay.title === flightTitle, !russian)
                tryVerify(() => !findChild(screen.Overlay.overlay, item)?.visible)
            }
            coverageCheck.imageWidthPx = 3840
            keyClick(Qt.Key_Space)
            verify(replay.playing)
        }

        function test_aboutDialog() {
            openMenuItem("aboutItem")
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "versionLabel")?.visible)
            verify(findChild(overlay, "licenseText").text.includes("https://www.gnu.org/licenses/gpl-3.0.html"))
            tryVerify(() => !findChild(overlay, "aboutItem")?.visible)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !findChild(overlay, "versionLabel")?.visible)
            keyClick(Qt.Key_Space)
            verify(replay.playing)
        }

        function test_timelineSeeks() {
            const area = findChild(screen, "seekArea")
            mouseClick(area, area.width / 2, 40)
            fuzzyCompare(replay.positionS, replay.durationS / 2, 2)

            mousePress(area, 10, 40)
            mouseMove(area, area.width + 500, 40)
            mouseRelease(area)
            compare(replay.positionS, replay.durationS)
        }

        function test_eventClickMovesCursorAndMap() {
            const list = findChild(screen, "eventList")
            compare(list.count, 7)
            const event = replay.events[1]
            mouseClick(list.itemAtIndex(1))
            fuzzyCompare(replay.positionS, event.timeS, 0.001)
            verify(replay.gpsLost)
            const center = findChild(screen, "flightMap").map.center
            verify(center.distanceTo(event.coordinate) < 1)
            keyClick(Qt.Key_Space)
            verify(replay.playing)
        }

        function test_pageOfATabIsHidden() {
            const map = findChild(screen, "flightMap")
            const list = findChild(screen, "eventList")
            const width = map.width
            clickItem("eventsTab")
            verify(!list.visible)
            tryVerify(() => map.width > width + 266)
            clickItem("objectsTab")
            verify(findChild(screen, "drawMarkerButton").visible)
            clickItem("eventsTab")
            verify(list.visible)
            tryCompare(map, "width", width)
        }

        function test_longListShowsThatItGoesOn() {
            openTab("eventsTab")
            const list = findChild(screen, "eventList")
            tryVerify(() => list.itemAtIndex(1))
            screen.anchors.bottomMargin = screen.height - 500
            tryVerify(() => list.contentHeight > list.height)
            const bar = list.ScrollBar.vertical
            verify(bar.visible && bar.contentItem.opacity === 1)
            list.contentY = 60
            const count = replay.events.length
            // A new event must not take the reader back to the beginning.
            replay.batteryLimitPercent = 1
            compare(replay.events.length, count - 1)
            compare(list.contentY, 60)
            replay.batteryLimitPercent = 20
            compare(replay.events.length, count)
            compare(list.contentY, 60)
            screen.anchors.bottomMargin = 0
            tryVerify(() => !bar.visible || list.contentHeight > list.height)
        }

        function test_messagesFollowCursor() {
            openTab("messagesTab")
            const list = findChild(screen, "messageList")
            tryVerify(() => list.itemAtIndex(1))
            replay.seek(300)
            compare(list.currentIndex, 0)
            mouseClick(list.itemAtIndex(1))
            compare(list.currentIndex, 1)
            verify(replay.positionS > 929)
        }

        function test_limitChangesEvents() {
            openMenuItem("limitsItem")
            const box = findChild(screen.Overlay.overlay, "altitudeLimitBox")
            tryVerify(() => box.visible)
            mouseClick(box.up.indicator)
            compare(replay.altitudeLimitM, 130)
            compare(replay.warningCount, 4)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !box.visible)
            replay.altitudeLimitM = 120
        }

        function test_hoverShowsTimeWithoutSeeking() {
            const area = findChild(screen, "seekArea")
            const label = findChild(screen, "hoverTime")
            mouseMove(area, area.width / 2, 40)
            tryVerify(() => label.visible)
            compare(label.text, "0:09:21")
            compare(replay.positionS, 0)
            mouseMove(screen, 5, 5)
            tryVerify(() => !label.visible)
        }

        function test_keyboard() {
            keyClick(Qt.Key_Right)
            compare(replay.positionS, 5)
            keyClick(Qt.Key_Left)
            keyClick(Qt.Key_Left)
            compare(replay.positionS, 0)
            keyClick(Qt.Key_Space)
            verify(replay.playing)
            keyClick(Qt.Key_Space)
            verify(!replay.playing)
        }

        function test_keyboardAfterClick() {
            mouseClick(findChild(screen, "chartsButton"))
            keyClick(Qt.Key_Space)
            verify(replay.playing)
            keyClick(Qt.Key_Space)
            verify(!replay.playing)
            clickItem("chartsButton") // the other tests need the space on the screen
        }

        function test_droneIsDrawnAtItsPosition() {
            const view = findChild(screen, "flightMap")
            const arrow = findChild(view, "vehicleArrow")
            for (const timeS of [100, 255, 500, 1000]) {
                replay.seek(timeS)
                wait(50)
                const drawn = arrow.mapToItem(view, arrow.width / 2, arrow.height / 2)
                const expected = view.map.fromCoordinate(replay.coordinate, false)
                fuzzyCompare(drawn.x, expected.x, 1.5)
                fuzzyCompare(drawn.y, expected.y, 1.5)
            }
        }

        function test_wholeTrackIsVisible() {
            const view = findChild(screen, "flightMap")
            for (const zoomLevel of [5, 19]) {
                view.map.zoomLevel = zoomLevel
                replay.open(Qt.resolvedUrl("../data/survey_flight.tlog"))
                tryCompare(replay, "loading", false)
                checkTrackFits(view)
            }
        }

        function test_trackFitsNextToTheVideo() {
            const view = findChild(screen, "flightMap")
            const width = view.width
            addVideo()
            tryVerify(() => view.width < width - 200)
            wait(0) // the map follows its new size a moment later
            checkTrackFits(view)

            // A place that the user has chosen stays.
            view.map.zoomLevel = 19
            clickItem("closeVideoButton")
            tryCompare(view, "width", width)
            wait(0)
            compare(view.map.zoomLevel, 19)
            clickItem("videoButton")
            choose("removeVideo")
        }

        function checkTrackFits(view: Item) {
            let left = view.width
            let right = 0
            for (const coordinate of replay.track) {
                const point = view.map.fromCoordinate(coordinate, false)
                if (point.x < 0 || point.y < 0 || point.x > view.width || point.y > view.height)
                    fail("outside of the map: " + coordinate)
                left = Math.min(left, point.x)
                right = Math.max(right, point.x)
            }
            verify(right - left > view.width / 2)
        }

        function test_failedOpenShowsReason() {
            const status = findChild(screen, "statusText")
            verify(!status.visible)
            replay.open(Qt.resolvedUrl("no_such_file.tlog"))
            tryCompare(replay, "loading", false)
            verify(status.visible)
            compare(status.text, replay.errorText)
            mouseClick(findChild(screen, "closeErrorButton"))
            verify(!status.visible)
            verify(replay.loaded)
        }

        // A coordinate read from an object changes together with the object.
        function copyOf(coordinate) {
            return QtPositioning.coordinate(coordinate.latitude, coordinate.longitude, coordinate.altitude)
        }

        // Metres from the takeoff point, like in tools/flight_sim.py.
        function mapPoint(eastM: real, northM: real): point {
            return findChild(screen, "flightMap").map.fromCoordinate(
                QtPositioning.coordinate(-35.3633 + northM / 111320, 149.1652 + eastM / 90791), false)
        }

        function mapPlace(eastM: real, northM: real) {
            return QtPositioning.coordinate(-35.3633 + northM / 111320, 149.1652 + eastM / 90791)
        }

        function clickMap(eastM: real, northM: real) {
            const point = mapPoint(eastM, northM);
            mouseClick(findChild(screen, "flightMap"), point.x, point.y)
        }

        // Something may have just appeared, and it takes a few frames to arrange the screen.
        function waitUntilArranged(item: Item) {
            let place = null
            tryVerify(() => {
                wait(50)
                const previous = place
                place = item.mapToItem(screen, 0, 0)
                return item.visible && previous !== null && previous.x === place.x && previous.y === place.y
            })
        }

        function clickItem(name: string) {
            const item = findChild(screen, name)
            waitUntilArranged(item)
            scrollTo(item)
            mouseClick(item)
        }

        // One more click on an open tab would hide its page.
        function openTab(name: string) {
            if (!findChild(screen, name).checked)
                clickItem(name)
        }

        // Moves a long panel until the item is visible.
        function scrollTo(item: Item) {
            let view = item.parent
            while (view && !(view instanceof Flickable))
                view = view.parent
            if (!view)
                return
            const y = item.mapToItem(view, 0, 0).y
            if (y < 0 || y + item.height > view.height)
                view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, view.contentY + y))
        }

        function openMenuItem(name: string) {
            mouseClick(findChild(screen, "menuButton"))
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, name)?.width > 0)
            mouseClick(findChild(overlay, name))
        }

        // Chooses from the menu under the video.
        // The button of an action, or its place in the menu when the row is too narrow.
        function choose(action: string) {
            if (findChild(screen, action + "Button").visible) {
                clickItem(action + "Button")
                return
            }
            const name = action + "Item"
            clickItem("moreButton")
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, name)?.width > 0)
            waitUntilArranged(findChild(overlay, name))
            mouseClick(findChild(overlay, name))
        }

        // Chooses from the menu of a marker or a line.
        function openActions(row: Item, name: string) {
            const button = findChild(row, "actionsButton")
            waitUntilArranged(button)
            scrollTo(button)
            mouseClick(button)
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, name)?.width > 0)
            waitUntilArranged(findChild(overlay, name))
            mouseClick(findChild(overlay, name))
        }

        function unfold(name: string) {
            const group = findChild(screen, name)
            if (group.open)
                return
            const button = findChild(group, "foldButton")
            waitUntilArranged(button)
            scrollTo(button)
            mouseClick(button)
            verify(group.open)
        }

        function openCoverageTab() {
            openTab("coverageTab")
            tryVerify(() => findChild(screen, "outlineButton").visible)
        }

        function test_siteIsOutlinedWithTheMouse() {
            openCoverageTab()
            clickItem("outlineButton")
            const map = findChild(screen, "flightMap")
            verify(map.outlining)
            verify(!findChild(screen, "mapButton").visible)
            clickMap(-150, -90)
            clickMap(200, -90)
            clickMap(200, 80)
            clickMap(-150, 80)
            clickMap(-150, -90)
            verify(!map.outlining)
            compare(flightNotes.site.length, 4)
            verify(!coverageCheck.place.coordinate.isValid) // the clicks drew, they did not ask
            tryCompare(coverageCheck, "busy", false)
            compare(coverageCheck.gaps.length, 1) // the strip of the lost link is outside

            clickItem("clearSiteButton")
            compare(flightNotes.site.length, 0)
        }

        function test_outlineKeys() {
            openCoverageTab()
            clickItem("outlineButton")
            const map = findChild(screen, "flightMap")
            clickMap(0, 0)
            clickMap(50, 0)
            clickMap(50, 50)
            keyClick(Qt.Key_Backspace)
            keyClick(Qt.Key_Return)
            verify(map.outlining) // two corners are not an area
            clickMap(50, 50)
            keyClick(Qt.Key_Return)
            verify(!map.outlining)
            compare(flightNotes.site.length, 3)

            clickItem("outlineButton")
            clickMap(0, 0)
            keyClick(Qt.Key_Escape)
            verify(!map.outlining)
            compare(flightNotes.site.length, 3) // the old site stays
        }

        function test_routeIsDrawnAndEdited() {
            openTab("planTab")
            clickItem("drawRouteButton")
            clickMap(-100, 0)
            clickMap(0, 50)
            clickMap(100, 0)
            keyClick(Qt.Key_Return)
            compare(flightPlan.route.length, 3)
            compare(flightPlan.route[1].heightM, 40)
            // From the takeoff place of the open flight and back to it.
            compare(flightPlan.wayThere, [replay.takeoffCoordinate, flightPlan.route[0].coordinate])
            compare(flightPlan.wayBack, [flightPlan.route[2].coordinate, replay.takeoffCoordinate])
            verify(findChild(screen, "homeSign").visible)
            verify(!coverageCheck.place.coordinate.isValid)

            // The dashes move with the drone. New ones would appear a moment later, and the line would blink.
            const map = findChild(screen, "flightMap")
            const dashes = () => map.map.mapItems.filter(item => item.objectName === "wayDash")
            tryVerify(() => dashes().length === 24)
            const before = dashes()
            const places = before.map(dash => dash.path[0].longitude)
            flightPlan.start = replay.takeoffCoordinate.atDistanceAndAzimuth(100, 90)
            verify(before.some((dash, i) => dash.path[0].longitude !== places[i]))
            verify(dashes().every((dash, i) => dash === before[i]))
            flightPlan.start = Qt.binding(() => replay.routeStart)

            // Only the dragged point moves, and the map stays.
            const center = copyOf(map.map.center)
            const last = flightPlan.route[2].coordinate
            const from = mapPoint(0, 50)
            // On a busy computer the new points take their places some frames later.
            tryVerify(() => map.map.mapItems.some(item => {
                if (item.sourceItem?.objectName !== "routePointSign")
                    return false
                const sign = item.sourceItem.mapToItem(map, 11, 11)
                return Math.abs(sign.x - from.x) < 3 && Math.abs(sign.y - from.y) < 3
            }))
            mouseDrag(map, from.x, from.y, 0, -20)
            tryVerify(() => flightPlan.route[1].coordinate.latitude > -35.3633 + 52 / 111320)
            compare(flightPlan.route[2].coordinate, last)
            wait(300) // the map would still slide
            compare(map.map.center, center)

            unfold("pointsGroup")
            clickItem("removePointButton")
            compare(flightPlan.route.length, 2)
            flightPlan.setPointHeight(1, 60)
            clickItem("drawRouteButton") // goes on from the last point
            clickMap(100, -50)
            keyClick(Qt.Key_Return)
            compare(flightPlan.route.map(point => point.heightM), [40, 60, 40])

            clickItem("drawFenceButton")
            clickMap(-150, -30)
            clickMap(150, -30)
            clickMap(150, 85)
            clickMap(-150, 85)
            keyClick(Qt.Key_Return)
            compare(flightPlan.fence.length, 4)
            compare(flightPlan.problems.length, 1) // the last point is outside
            clickItem("clearRouteButton")
            compare(flightPlan.problems.length, 0)
            clickItem("clearFenceButton")
            compare(flightPlan.fence.length, 0)
        }

        function test_flightIsComparedWithThePlan() {
            openTab("planTab")
            verify(!findChild(screen, "farthestButton").visible)
            // Along the first line of the flight, 100 metres south of home.
            flightPlan.routePath = [QtPositioning.coordinate(-35.364198, 149.1640),
                                    QtPositioning.coordinate(-35.364198, 149.1665)]
            tryVerify(() => findChild(screen, "farthestButton").visible)
            clickItem("farthestButton")
            verify(replay.positionS > 100)
            verify(!screen.mapFollows)
        }

        function test_routeOverTheSite() {
            flightNotes.site = [mapPlace(-200, -90), mapPlace(200, -90), mapPlace(200, 80), mapPlace(-200, 80)]
            openCoverageTab()
            // The first result opens new rows above the button.
            tryCompare(coverageCheck, "busy", false)
            clickItem("siteRouteButton")
            const overlay = screen.Overlay.overlay
            const make = findChild(overlay, "makeSiteRouteButton")
            waitUntilArranged(make)
            // From 40 m the frame is 37 m wide, and 30 m remain without the overlap.
            verify(findChild(overlay, "siteRouteSummary").text.startsWith("Strips: 6."))
            mouseClick(make)
            compare(flightPlan.route.length, 12)
            tryVerify(() => findChild(screen, "drawRouteButton").visible)
        }

        function test_routeOverTheGaps() {
            flightNotes.site = [mapPlace(-200, -90), mapPlace(200, -90), mapPlace(200, 80), mapPlace(-200, 80)]
            openCoverageTab()
            tryVerify(() => coverageCheck.gaps.length === 2)
            clickItem("gapRouteButton")
            const overlay = screen.Overlay.overlay
            const make = findChild(overlay, "makeSiteRouteButton")
            waitUntilArranged(make)
            // Two for the gap of 73 x 33 m and one for the narrow one.
            verify(findChild(overlay, "siteRouteSummary").text.startsWith("Strips: 3."))
            mouseClick(make)
            compare(flightPlan.route.length, 6)

            // The other button still films the whole site.
            openCoverageTab()
            clickItem("siteRouteButton")
            waitUntilArranged(make)
            verify(findChild(overlay, "siteRouteSummary").text.startsWith("Strips: 6."))
        }

        function test_lineIsMeasured() {
            openTab("objectsTab")
            clickItem("drawLineButton")
            clickMap(-100, 0)
            const length = findChild(screen, "drawnLength")
            verify(!length.visible)
            clickMap(100, 0)
            verify(length.visible)
            fuzzyCompare(parseInt(length.text), 200, 2)
            keyClick(Qt.Key_Return)
            compare(flightPlan.lines.length, 1)
            compare(flightPlan.lines[0].name, "Line 1")
            verify(!flightPlan.lines[0].closed)

            const list = findChild(screen, "lineList")
            openActions(list.itemAt(0), "renameLineItem")
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "lineNameField")?.activeFocus ?? false)
            for (const key of "Road")
                keyClick(key)
            keyClick(Qt.Key_Return)
            compare(flightPlan.lines[0].name, "Road")
            keyClick(Qt.Key_Space)
            verify(replay.playing)

            // The rows show their own lines after another one is gone.
            flightPlan.addLine(flightPlan.lines[0].path, "Pipe")
            flightPlan.removeLine(0)
            compare(list.itemAt(0).text, "Pipe")
        }

        function test_lineBecomesAnArea() {
            openTab("objectsTab")
            clickItem("drawLineButton")
            clickMap(-100, 0)
            clickMap(100, 0)
            clickMap(100, 80)
            clickMap(-100, 0)
            compare(flightPlan.lines.length, 1)
            verify(flightPlan.lines[0].closed)
            compare(flightPlan.lines[0].path.length, 3)
            compare(flightPlan.lines[0].name, "Area 1")

            clickItem("drawAreaButton")
            clickMap(-100, -20)
            clickMap(100, -20)
            keyClick(Qt.Key_Return) // two corners are not an area
            clickMap(0, -80)
            keyClick(Qt.Key_Return)
            compare(flightPlan.lines.length, 2)
            compare(flightPlan.lines[1].name, "Area 2")
        }

        function test_routeAlongALine() {
            flightPlan.addLine([mapPlace(-100, 0), mapPlace(0, 40), mapPlace(100, 0)], "Road")
            openTab("objectsTab")
            mouseClick(findChild(findChild(screen, "lineList").itemAt(0), "actionsButton"))
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "routeAlongItem") !== null)
            const along = findChild(overlay, "routeAlongItem")
            verify(!findChild(overlay, "routeOverItem").visible)
            waitUntilArranged(along)
            mouseClick(along)
            const make = findChild(overlay, "makeSiteRouteButton")
            waitUntilArranged(make)
            mouseClick(make)
            compare(flightPlan.route.length, 3)
            compare(flightPlan.route[1].coordinate, flightPlan.lines[0].path[1])
            compare(flightPlan.lines.length, 1)
        }

        function test_placeShowsMomentsAndSeeks() {
            clickMap(0, -100)
            verify(coverageCheck.place.coordinate.isValid)
            const list = findChild(screen, "momentList")
            tryVerify(() => list.visible && list.count === 1)
            tryVerify(() => list.itemAtIndex(0) !== null)
            waitForPolish(screen.Window.window)
            mouseClick(list.itemAtIndex(0))
            fuzzyCompare(replay.positionS, 193, 1)

            // The card is above the map and keeps its clicks.
            const place = coverageCheck.place.coordinate
            clickItem("detailFact")
            compare(coverageCheck.place.coordinate, place)
            clickItem("closePlaceButton")
            verify(!coverageCheck.place.coordinate.isValid)
        }

        function test_savedSizeIsShown() {
            for (const width of [3840, 1000, 1920]) {
                coverageCheck.imageWidthPx = width
                const panel = createTemporaryObject(newCoveragePanel, screen, { width: 300, height: 600 })
                waitForPolish(screen.Window.window)
                compare(findChild(panel, "sizeBox").editText, width + " x 2160")
            }
            coverageCheck.imageWidthPx = 3840
        }

        function test_photosCountInsteadOfVideo() {
            openCoverageTab()
            const box = findChild(screen, "filmingBox")
            verify(!box.visible)
            replay.open(drone.photoFlight())
            tryCompare(replay, "loading", false)
            tryVerify(() => box.visible)
            compare(box.currentIndex, 0)
            verify(box.currentText.startsWith("Only the photos: "))
            compare(findChild(screen, "sizeBox").editText, "3840 x 2160")
            tryCompare(coverageCheck, "busy", false)
            clickMap(0, -100)
            const heading = findChild(screen, "momentHeading")
            compare(heading.text, "On photos: 2, best detail first")

            clickItem("filmingBox")
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            compare(flightNotes.filming, FlightNotes.WholeFlight)
            compare(box.currentIndex, 1)
            tryCompare(coverageCheck, "busy", false)
            compare(coverageCheck.place.moments.length, 1)
            flightNotes.filming = FlightNotes.NotChosen
        }

        function test_flightsAreCountedTogether() {
            openCoverageTab()
            coverageCheck.addFlights([drone.nextFlight(), Qt.resolvedUrl("no_such_file.tlog")])
            tryCompare(coverageCheck, "busy", false)
            const list = findChild(screen, "addedFlightList")
            compare(list.count, 2)
            compare(list.itemAt(0).modelData.name, "next_day.tlog")
            compare(list.itemAt(0).problem, "")
            compare(list.itemAt(0).modelData.startText, "13 May 2026, 10:30 UTC")
            compare(list.itemAt(1).problem, "Cannot be read as a flight log.")

            clickMap(0, -100)
            const moments = findChild(screen, "momentList")
            tryVerify(() => moments.visible && moments.count === 2)
            tryVerify(() => moments.itemAtIndex(1) !== null)
            waitForPolish(screen.Window.window)
            // The cursor cannot go into the other flight.
            replay.seek(10)
            const other = moments.itemAtIndex(0).fromOpenFlight ? 1 : 0
            mouseClick(moments.itemAtIndex(other))
            compare(replay.positionS, 10)
            mouseClick(moments.itemAtIndex(1 - other))
            fuzzyCompare(replay.positionS, 193, 1)

            const remove = findChild(list.itemAt(0), "removeFlightButton")
            waitUntilArranged(remove)
            scrollTo(remove)
            mouseClick(remove)
            compare(flightNotes.addedFlights.length, 1)
            tryVerify(() => coverageCheck.place.moments.length === 1)
            flightNotes.addedFlights = []
        }

        function test_markerIsAddedAndEdited() {
            clickMap(0, -100)
            clickItem("addMarkerButton")
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "markerNameField") !== null)
            const nameField = findChild(overlay, "markerNameField")
            tryVerify(() => nameField.activeFocus)
            for (const key of "Roof")
                keyClick(key)
            keyClick(Qt.Key_Return)
            compare(flightNotes.markers.length, 1)
            compare(flightNotes.markers[0].name, "Roof")
            fuzzyCompare(flightNotes.markers[0].timeS, 193, 1)
            tryVerify(() => findChild(screen, "placeName") !== null)
            compare(findChild(screen, "placeName").text, "Roof")

            // The sign on the map and the line in the list lead to the same moment.
            coverageCheck.clearPlace()
            tryVerify(() => !nameField.visible)
            tryVerify(() => findChild(screen, "placeSign") !== null)
            waitUntilArranged(findChild(screen, "placeSign"))
            // Whoever clicks the map already sees the place, so the map stays.
            const map = findChild(screen, "flightMap")
            const center = copyOf(map.map.center)
            clickMap(0, -100)
            fuzzyCompare(replay.positionS, 193, 1)
            wait(300)
            compare(map.map.center, center)
            replay.seek(0)
            openTab("objectsTab")
            const list = findChild(screen, "markerList")
            tryVerify(() => list.itemAt(0) !== null)
            waitUntilArranged(list.itemAt(0))
            mouseClick(list.itemAt(0), 40, 20)
            fuzzyCompare(replay.positionS, 193, 1)

            openActions(list.itemAt(0), "editMarkerItem")
            tryVerify(() => nameField.activeFocus)
            compare(nameField.text, "Roof")
            const remove = findChild(overlay, "deleteMarkerButton")
            waitUntilArranged(remove)
            mouseClick(remove)
            compare(flightNotes.markers.length, 0)
            tryVerify(() => !remove.visible)
            keyClick(Qt.Key_Space)
            verify(replay.playing)
        }

        function test_markerIsPlacedFromThePanel() {
            openTab("objectsTab")
            clickItem("drawMarkerButton")
            verify(findChild(screen, "outlineBar").visible)
            clickMap(0, -100)
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "markerNameField") !== null)
            const nameField = findChild(overlay, "markerNameField")
            tryVerify(() => nameField.activeFocus)
            verify(!findChild(screen, "outlineBar").visible)
            compare(nameField.text, "Marker 1")
            keyClick(Qt.Key_Return)
            compare(flightNotes.markers[0].name, "Marker 1")
            flightNotes.removeMarker(0)
        }

        function openMapPanel() {
            clickItem("mapButton")
            const box = findChild(screen.Overlay.overlay, "coverageLayerBox")
            tryVerify(() => box.visible)
            waitUntilArranged(box)
            return box
        }

        // Presses a button of a dialog.
        function confirm(name: string) {
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, name) !== null)
            const button = findChild(overlay, name)
            waitUntilArranged(button)
            mouseClick(button)
        }

        function test_routeAndCameraFromTheMap() {
            liveLink.logFolder = drone.logFolder()
            liveLink.localOnly = true
            liveLink.port = drone.freePort()
            liveLink.start()
            drone.stand(liveLink.port)
            tryVerify(() => findChild(screen, "enableCommandsButton").visible)
            const column = findChild(screen, "enableCommandsButton").width
            clickItem("enableCommandsButton")
            confirm("acceptCommandsButton")
            tryVerify(() => findChild(screen, "takeOffButton").enabled)

            flightPlan.routePath = [QtPositioning.coordinate(-35.3633, 149.1652),
                                    QtPositioning.coordinate(-35.3625, 149.1660)]
            openTab("planTab")
            const button = findChild(screen, "flyRouteButton")
            const note = findChild(screen, "sendFirstNote")
            verify(note.visible && !button.visible)
            clickItem("takeOffButton")
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "routeNote")?.visible)
            keyClick(Qt.Key_Escape)
            tryVerify(() => findChild(overlay, "routeNote") === null)

            clickItem("sendRouteButton")
            confirm("confirmPlanButton")
            tryVerify(() => button.visible)
            verify(!note.visible)
            tryVerify(() => findChild(overlay, "confirmPlanButton") === null)
            // The camera zooms while the button is held.
            drone.giveCamera(60)
            tryVerify(() => findChild(screen, "cameraButton").visible)
            clickItem("cameraButton")
            tryVerify(() => findChild(overlay, "cameraZoomInButton") !== null)
            const zoomIn = findChild(overlay, "cameraZoomInButton")
            waitUntilArranged(zoomIn)
            tryCompare(findChild(overlay, "zoomText"), "text", "Zoom, the camera sees 60°")
            mousePress(zoomIn)
            tryVerify(() => drone.zoomDirection() === 1)
            mouseRelease(zoomIn)
            tryVerify(() => drone.zoomDirection() === 0)
            tryVerify(() => findChild(screen, "accuracyNote").text.includes("The camera was zoomed"))
            keyClick(Qt.Key_Escape)

            const missionStart = 300
            verify(!drone.wasTold(missionStart))
            clickItem("flyRouteButton")
            confirm("confirmPlanButton")
            tryVerify(() => drone.wasTold(missionStart))

            // The column keeps its width, whatever is in it.
            const answer = findChild(screen, "commandStatus")
            verify(answer.visible)
            // Next to the buttons: below them it would leave the map.
            verify(answer.mapToItem(screen, 0, 0).x >= findChild(screen, "stopButton").mapToItem(screen, column, 0).x)
            for (const name of ["mapButton", "takeOffButton", "flyRouteButton", "stopButton", "cameraButton"])
                compare(findChild(screen, name).width, column, name)

            // The buttons fit into a low window, in two columns.
            tryVerify(() => findChild(overlay, "confirmPlanButton") === null)
            screen.anchors.bottomMargin = screen.height - 600
            const map = findChild(screen, "flightMap")
            const last = findChild(screen, "steeringButton")
            tryVerify(() => map.height < 400 && last.mapToItem(map, 0, last.height).y < map.height)
            screen.anchors.bottomMargin = 0

            liveLink.stop()
            drone.land()
        }

        function test_manualControl() {
            liveLink.logFolder = drone.logFolder()
            liveLink.localOnly = true
            liveLink.port = drone.freePort()
            liveLink.start()
            drone.hover(liveLink.port)
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(screen, "enableCommandsButton").visible)
            clickItem("enableCommandsButton")
            tryVerify(() => findChild(overlay, "acceptCommandsButton") !== null)
            const accept = findChild(overlay, "acceptCommandsButton")
            waitUntilArranged(accept)
            mouseClick(accept)
            tryVerify(() => findChild(screen, "steeringButton").enabled)
            const panel = findChild(screen, "steeringPanel")
            verify(!panel.visible)
            clickItem("steeringButton")
            verify(panel.visible)

            // The drone flies its route until the user takes it over.
            const stick = findChild(screen, "moveStick")
            verify(!stick.enabled)
            clickItem("takeControlButton")
            tryVerify(() => stick.enabled)
            compare(drone.speedCount(), 0)

            const middle = stick.width / 2
            const map = findChild(screen, "flightMap").map
            const center = copyOf(map.center)
            const zoomLevel = map.zoomLevel
            mousePress(stick, middle + 30, middle)
            tryVerify(() => drone.speedCount() > 1)
            compare(drone.lastSpeeds().right, 0) // only the movement counts
            mouseMove(stick, middle + 30, middle - stick.height, -1, Qt.LeftButton)
            tryVerify(() => drone.lastSpeeds().forward > 2.9)
            compare(map.center, center) // the map below stays
            mouseRelease(stick, middle + 30, middle - stick.height)
            tryVerify(() => drone.lastSpeeds().forward === 0)
            mousePress(panel, 4, 4)
            mouseMove(panel, 44, 44, -1, Qt.LeftButton)
            mouseMove(panel, 84, 84, -1, Qt.LeftButton)
            compare(map.center, center)
            mouseRelease(panel, 84, 84)
            mouseWheel(stick, middle, middle, 0, 120)
            compare(map.zoomLevel, zoomLevel)
            verify(!findChild(screen, "followButton").visible)

            // A window without focus must not fly the drone.
            const height = findChild(screen, "heightStick")
            mousePress(height, middle, middle)
            mouseMove(height, middle, middle - height.height, -1, Qt.LeftButton)
            tryVerify(() => drone.lastSpeeds().up > 1.9)
            otherWindow.show()
            otherWindow.requestActivate()
            tryVerify(() => !height.held)
            tryVerify(() => drone.lastSpeeds().up === 0)
            otherWindow.close()
            screen.Window.window.requestActivate()
            tryVerify(() => screen.Window.window.active)
            mouseMove(height, middle, middle - 40, -1, Qt.LeftButton)
            verify(!height.held)
            mouseRelease(height, middle, middle)

            // The keyboard. Two keys at once are not faster than one.
            mouseClick(screen, 2, 2)
            tryVerify(() => panel.keysReady)
            keyPress(Qt.Key_W)
            keyPress(Qt.Key_D)
            tryVerify(() => Math.abs(drone.lastSpeeds().forward - drone.lastSpeeds().right) < 0.01
                            && Math.abs(Math.hypot(drone.lastSpeeds().forward, drone.lastSpeeds().right) - 3) < 0.2)
            keyRelease(Qt.Key_D)
            tryVerify(() => drone.lastSpeeds().right === 0 && drone.lastSpeeds().forward > 2.9)
            keyRelease(Qt.Key_W)
            tryVerify(() => drone.lastSpeeds().forward === 0)
            drone.pressCyrillicW(screen, true)
            tryVerify(() => drone.lastSpeeds().forward > 2.9)
            drone.pressCyrillicW(screen, false)
            tryVerify(() => drone.lastSpeeds().forward === 0)
            keyPress(Qt.Key_C)
            tryVerify(() => drone.lastSpeeds().up > 1.9)
            openMenuItem("aboutItem") // a dialog takes the keys
            tryVerify(() => drone.lastSpeeds().up === 0)
            verify(!height.held)
            keyRelease(Qt.Key_C)
            keyClick(Qt.Key_Escape)

            // In a low window the button that stops the drone is still there.
            screen.anchors.bottomMargin = screen.height - 600
            tryVerify(() => panel.small && panel.y >= 0)
            screen.anchors.bottomMargin = 0
            tryVerify(() => !panel.small)

            // The space bar stops the drone and does not touch the playback.
            tryVerify(() => panel.keysReady)
            const following = replay.following
            keyClick(Qt.Key_Space)
            tryVerify(() => !stick.enabled)
            compare(replay.following, following)

            clickItem("closeSteeringButton")
            verify(!panel.visible)
            liveLink.stop()
            tryVerify(() => !liveLink.active)
            drone.land()
        }

        function addVideo() {
            const panel = findChild(screen, "videoPanel")
            panel.video.open(drone.surveyVideo())
            tryVerify(() => panel.player.loaded)
            waitUntilArranged(panel)
            return panel
        }

        function test_peopleInTheVideo() {
            const panel = findChild(screen, "videoPanel")
            if (!panel.search.available)
                skip("Built without ONNX Runtime.")
            panel.video.open(drone.videoWithSquares(1))
            tryVerify(() => panel.player.loaded)
            waitUntilArranged(panel)
            clickItem("peopleButton")
            const group = findChild(screen, "hintsGroup")
            verify(group.visible)
            compare(findChild(group, "badge").text, "experimental")
            verify(!findChild(findChild(screen, "markersGroup"), "badge").visible)
            panel.search.modelPath = "missing.onnx"
            verify(findChild(group, "chooseModelButton").visible)
            verify(!findChild(group, "searchPeopleButton").visible)

            panel.search.modelPath = panel.search.pathOf(drone.redFinder())
            clickItem("searchPeopleButton")
            tryCompare(panel.search, "running", false, 20000)
            compare(panel.search.errorText, "")
            compare(findChild(group, "searchState").text, "The whole video has been searched.")
            const list = findChild(group, "hintList")
            compare(list.count, 1)
            const row = list.itemAt(0)
            tryCompare(findChild(row, "hintPicture"), "status", Image.Ready)
            compare(findChild(screen, "hintTicks").count, 1)
            const map = findChild(screen, "flightMap")
            tryVerify(() => findChild(map, "hintSign"))

            waitUntilArranged(row)
            mouseClick(row, 5, 5)
            fuzzyCompare(replay.positionS, 302, 0.1)
            const marks = findChild(panel, "hintMarks")
            compare(marks.count, 1)
            verify(marks.itemAt(0).visible)
            verify(coverageCheck.place.coordinate.isValid)

            const button = findChild(row, "verdictButton" + HintSearch.Clue)
            scrollTo(button)
            mouseClick(button)
            tryCompare(list, "count", 0)
            compare(flightNotes.markers.length, 1)
            compare(flightNotes.markers[0].name, "A clue")
            tryVerify(() => findChild(map, "placeSign")?.found ?? false)

            clickItem("showCheckedBox")
            tryCompare(list, "count", 1)
            const back = findChild(list.itemAt(0), "verdictButton" + HintSearch.Unchecked)
            waitUntilArranged(back)
            scrollTo(back)
            mouseClick(back)
            tryVerify(() => flightNotes.markers.length === 0)
            panel.search.showChecked = false
            panel.search.modelPath = ""
        }

        function test_crowdInTheVideo() {
            const panel = findChild(screen, "videoPanel")
            if (!panel.search.available)
                skip("Built without ONNX Runtime.")
            panel.video.open(drone.videoWithSquares(5))
            tryVerify(() => panel.player.loaded)
            waitUntilArranged(panel)
            clickItem("peopleButton")
            const group = findChild(screen, "hintsGroup")
            panel.search.modelPath = panel.search.pathOf(drone.redFinder())
            clickItem("searchPeopleButton")
            tryCompare(panel.search, "running", false, 20000)
            const list = findChild(group, "hintList")
            compare(list.count, 1)
            compare(findChild(screen, "hintTicks").count, 1)
            const row = list.itemAt(0)
            verify(!findChild(row, "hintRow"))
            verify(!findChild(row, "hintGroupPictures"))

            // From far away it is one sign. A click brings the map so close that it comes apart.
            const map = findChild(screen, "flightMap")
            const signs = findChild(map, "hintView")
            map.showCoordinate(panel.search.hints[0].coordinate)
            map.map.zoomLevel = 14
            tryCompare(signs, "count", 1)
            tryVerify(() => findChild(map, "hintSign")?.label === "5?")
            const sign = findChild(map, "hintSign")
            waitUntilArranged(sign)
            mouseClick(sign)
            verify(map.map.zoomLevel > 17)
            tryVerify(() => signs.count > 1)

            clickItem("hintGroupHeader")
            const pictures = findChild(row, "hintGroupPictures")
            compare(pictures.count, 5)
            fuzzyCompare(replay.positionS, 302, 0.1)
            waitUntilArranged(pictures.itemAt(4))
            scrollTo(pictures.itemAt(4))
            mouseClick(pictures.itemAt(4))
            compare(panel.search.chosenHint.number, pictures.itemAt(4).hint.number)
            compare(findChild(row, "chosenHint").hint.number, pictures.itemAt(4).hint.number)

            // The next one takes the place of the one that is checked.
            const nothing = findChild(row, "verdictButton" + HintSearch.Mistake)
            waitUntilArranged(nothing)
            scrollTo(nothing)
            mouseClick(nothing)
            tryCompare(pictures, "count", 4)
            compare(panel.search.chosenHint.number, pictures.itemAt(3).hint.number)
            clickItem("groupVerdictButton" + HintSearch.Person)
            tryCompare(list, "count", 0)
            compare(flightNotes.markers.length, 1)
            compare(flightNotes.markers[0].name, "Possibly people: 4")
            flightNotes.removeMarker(0)
            panel.search.modelPath = ""
        }

        function test_videoOfTheCamera() {
            replay.open(Qt.resolvedUrl("nothing.tlog"))
            liveLink.logFolder = drone.logFolder()
            liveLink.localOnly = true
            liveLink.port = drone.freePort()
            const overlay = screen.Overlay.overlay
            clickItem("linkButton")
            tryVerify(() => findChild(overlay, "addressField") !== null)
            const field = findChild(overlay, "addressField")
            const connectButton = findChild(overlay, "connectButton")
            waitUntilArranged(connectButton)
            verify(connectButton.enabled) // the video is optional
            field.forceActiveFocus()
            for (const letter of "camera")
                keyClick(letter)
            compare(field.text, "camera")
            verify(!connectButton.enabled)
            compare(screen.cameraAddress, "")
            field.text = drone.turnCameraOn()
            verify(connectButton.enabled)
            mouseClick(connectButton)
            compare(screen.cameraAddress, field.text)

            const panel = findChild(screen, "videoPanel")
            tryVerify(() => panel.visible)
            drone.hover(liveLink.port)
            tryVerify(() => replay.loaded)
            const sign = findChild(panel, "liveSign")
            tryVerify(() => sign.visible)
            compare(panel.video.alignment, FlightVideo.FromArrival)
            verify(!findChild(panel, "removeVideoButton").enabled)
            verify(findChild(screen, "videoButton").visible)
            tryVerify(() => panel.player.pictureTimeS > 2)

            // Back to the last second and forward again.
            const timeS = panel.player.pictureTimeS
            replay.seek(replay.positionS - 1)
            verify(!sign.visible)
            tryVerify(() => panel.player.pictureTimeS < timeS - 0.5)
            verify(panel.showsPicture)
            clickItem("nowButton")
            tryVerify(() => sign.visible)

            // An old picture is not shown as a new one.
            const frozen = findChild(panel, "frozenNote")
            verify(!frozen.visible)
            drone.silenceCamera(true)
            tryVerify(() => frozen.visible)
            verify(!sign.visible)
            drone.silenceCamera(false)
            tryVerify(() => !frozen.visible)

            choose("address")
            tryVerify(() => findChild(overlay, "stopVideoButton") !== null)
            const stop = findChild(overlay, "stopVideoButton")
            waitUntilArranged(stop)
            mouseClick(stop)
            tryVerify(() => !panel.video.recording)
            compare(panel.video.names.length, 1)
            verify(!panel.video.live)

            liveLink.stop()
            tryVerify(() => !liveLink.active)
            drone.land()
            drone.turnCameraOff()
            screen.cameraAddress = ""
            replay.seek(panel.video.startS + 1)
            tryVerify(() => panel.showsPicture && panel.player.pictureTimeS > 0.9)
            choose("removeVideo")
        }

        function test_buttonsFitIntoANarrowWindow() {
            const button = findChild(screen, "menuButton")
            screen.anchors.fill = undefined
            screen.width = 960
            for (const code of ["en", "ru"]) {
                speech.code = code
                const panel = addVideo()
                waitForRendering(screen)
                verify(button.mapToItem(screen, button.width, 0).x <= 960)
                verify(panel.mapToItem(screen, panel.width, 0).x <= 960)
                choose("removeVideo")
            }
            speech.code = "en"
            screen.anchors.fill = screen.parent
        }

        function test_actionsThatDoNotFitAreInTheMenu() {
            const panel = addVideo()
            const names = ["savePicture", "people", "address", "addVideo", "saveSeries", "forgetWatched", "removeVideo"]
            const buttons = () => names.filter(name => findChild(panel, name + "Button").visible)
            const more = findChild(panel, "moreButton")
            const offered = names.filter(name => name !== "address" && (name !== "people" || panel.search.available))
            let before = -1
            for (const width of [280, 420, 620, 1600]) {
                screen.anchors.fill = undefined
                screen.width = width + 700
                panel.SplitView.preferredWidth = width
                waitForRendering(screen)
                const shown = buttons()
                verify(shown.length > before, width + ": " + shown)
                before = shown.length
                compare(shown, offered.slice(0, shown.length))
                compare(more.visible, shown.length < offered.length)
                const last = more.visible ? more : findChild(panel, shown[shown.length - 1] + "Button")
                verify(last.mapToItem(panel, last.width, 0).x <= panel.width)
            }
            compare(before, offered.length)
            screen.anchors.fill = screen.parent
            panel.SplitView.preferredWidth = 500
            waitForRendering(screen)
            choose("removeVideo")
        }

        function test_videoNextToTheMap() {
            const button = findChild(screen, "videoButton")
            compare(button.text, "Add video…")
            verify(!findChild(screen, "videoRow").visible)
            const panel = addVideo()
            compare(button.text, "Hide video")
            verify(findChild(screen, "videoRow").visible)
            const row = findChild(screen, "videoRow")
            const area = findChild(screen, "seekArea")
            mouseMove(area, area.width / 2, row.y + row.height / 2)
            tryVerify(() => findChild(screen, "videoRowTip").visible)
            mouseMove(screen, 5, 5)
            const note = findChild(screen, "accuracyNote")
            const credit = findChild(screen, "attribution").parent
            verify(note.x + note.width <= credit.x || note.y + note.height <= credit.y)
            verify(findChild(panel, "alignmentNote").text.includes("telemetry"))
            verify(findChild(panel, "videoStatus").text.includes("0:05:00 – 0:05:08"))

            clickItem("goToVideoButton")
            fuzzyCompare(replay.positionS, 300, 0.01)
            tryVerify(() => panel.player.pictureSize.width > 0)
            verify(findChild(panel, "videoOutput").visible)
            replay.seek(304)
            tryVerify(() => Math.abs(panel.player.pictureTimeS - 4) < 0.05)

            clickItem("closeVideoButton")
            verify(!panel.visible)
            compare(button.text, "Show video")
            clickItem("videoButton")
            verify(panel.visible)

            choose("removeVideo")
            verify(!panel.visible)
            compare(button.text, "Add video…")
            compare(replay.positionS, 304)
        }

        function test_onlyAVideo() {
            replay.open(drone.silentVideo())
            tryCompare(replay, "loading", false)
            verify(replay.onlyVideo)
            const panel = findChild(screen, "videoPanel")
            tryVerify(() => panel.player.loaded)
            verify(panel.visible)
            const note = findChild(screen, "nothingOnMapNote")
            verify(note.visible)
            verify(note.x >= 0 && note.x + note.width <= note.parent.width)
            verify(note.contentItem.width <= note.availableWidth && note.contentItem.lineCount > 1)
            verify(!findChild(panel, "alignmentNote").visible)
            verify(!findChild(panel, "saveSeriesButton").enabled)
            replay.seek(1)
            tryVerify(() => Math.abs(panel.player.pictureTimeS - 1) < 0.05)

            compare(findChild(panel, "peopleButton").visible, panel.search.available)
            if (!panel.search.available)
                return
            clickItem("peopleButton")
            verify(findChild(screen, "hintsGroup").visible)
        }

        function test_enlargedPicture() {
            const panel = addVideo()
            const screen = findChild(panel, "videoScreen")
            const picture = findChild(panel, "pictureArea")
            const mark = findChild(panel, "placeMark")
            replay.seek(302)
            tryVerify(() => picture.visible && picture.width > 0)
            waitUntilArranged(picture)
            const whole = screen.picture
            fuzzyCompare(whole.width / whole.height, 16 / 9, 0.01)

            // The place under the mouse stays there.
            const x = whole.x + whole.width * 0.3
            const y = whole.y + whole.height * 0.4
            mouseWheel(screen, x, y, 0, 360)
            verify(screen.zoom > 1.9)
            fuzzyCompare(screen.picture.x + screen.picture.width * 0.3, x, 1)
            mouseClick(screen, x, y)
            verify(mark.visible)
            fuzzyCompare(mark.x, x, 1)
            fuzzyCompare(mark.y, y, 1)

            // A drag moves the picture and selects nothing.
            const place = coverageCheck.place.coordinate
            const before = screen.picture.x
            mouseDrag(screen, x, y, 40, 0, Qt.LeftButton, Qt.NoModifier, 30)
            fuzzyCompare(screen.picture.x, Math.min(0, before + 40), 1)
            compare(coverageCheck.place.coordinate, place)
            // Not further than to its edge.
            mouseDrag(screen, 5, y, screen.width - 10, 0, Qt.LeftButton, Qt.NoModifier, 30)
            fuzzyCompare(screen.picture.x, 0, 0.01)

            clickItem("marksButton")
            verify(!mark.visible)
            clickItem("marksButton")
            clickItem("wholePictureButton")
            compare(screen.zoom, 1)
            compare(screen.picture, whole)
            verify(!findChild(panel, "wholePictureButton").visible)
            clickItem("zoomInButton")
            compare(screen.zoom, 1.5)
            clickItem("zoomOutButton")
            compare(screen.zoom, 1)
        }

        function test_placeOnThePicture() {
            const panel = addVideo()
            const mark = findChild(panel, "placeMark")
            const picture = findChild(panel, "pictureArea")
            replay.seek(302)
            tryVerify(() => picture.visible && picture.width > 0)
            verify(!mark.visible)

            mouseClick(picture, picture.width * 0.25, picture.height * 0.5)
            verify(coverageCheck.place.coordinate.isValid)
            verify(mark.visible)
            fuzzyCompare(mark.x, picture.x + picture.width * 0.25, 1)
            fuzzyCompare(mark.y, picture.y + picture.height * 0.5, 1)
            // The drone flies on and the place moves down in the picture.
            const before = mark.y
            replay.seek(303)
            verify(mark.y > before + 5)

            // The same from the other side: a place on the map.
            coverageCheck.selectPlace(replay.coordinate)
            fuzzyCompare(coverageCheck.picturePlace.x, 0.5, 0.01)
            // The marker of the drone waits for the next message, up to 0.75 m of 26 m.
            fuzzyCompare(coverageCheck.picturePlace.y, 0.5, 0.03)
            replay.seek(600)
            verify(!mark.visible)
            panel.video.close()
        }

        function test_severalVideos() {
            const panel = addVideo()
            const box = findChild(panel, "videoBox")
            verify(!box.visible)
            panel.video.open(drone.surveyVideo(500))
            tryVerify(() => panel.player.loaded)
            verify(box.visible)
            compare(box.count, 2)
            compare(box.currentText, "survey_500.ts")
            compare(panel.video.spans.length, 2)
            replay.seek(302)
            compare(box.currentText, "survey_300.ts")
            choose("removeVideo")
            verify(panel.visible)
            verify(!box.visible)
            compare(findChild(panel, "videoName").text, "survey_500.ts")
        }

        function test_onlyTheVideoCounts() {
            openCoverageTab()
            const box = findChild(screen, "filmingBox")
            verify(!box.visible)
            addVideo()
            verify(box.visible)
            compare(box.currentIndex, 2)
            verify(findChild(screen, "wholeFlightNote").visible)
            tryVerify(() => coverageCheck.videoZone.northWest.isValid)
            // The test video has few pixels, so the detail does not matter here.
            const filmedM2 = () => coverageCheck.detailedM2 + coverageCheck.coarseM2
            const wholeM2 = filmedM2()

            replay.seek(304)
            coverageCheck.selectPlace(replay.coordinate)
            const list = findChild(screen, "momentList")
            tryVerify(() => list.itemAtIndex(0) !== null)
            verify(findChild(list.itemAtIndex(0), "onVideoMark").visible)

            clickItem("filmingBox")
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Return)
            compare(coverageCheck.filming, FlightNotes.OnlyVideo)
            verify(!findChild(screen, "wholeFlightNote").visible)
            tryCompare(coverageCheck, "busy", false)
            verify(filmedM2() < wholeM2 / 10)

            choose("removeVideo")
            verify(!box.visible)
            tryCompare(coverageCheck, "busy", false)
            fuzzyCompare(filmedM2(), wholeM2, 1)
            flightNotes.filming = FlightNotes.NotChosen
        }

        function test_objectsAreFolded() {
            openTab("objectsTab")
            for (const name of ["markersGroup", "linesGroup"]) {
                const group = findChild(screen, name)
                verify(group.open)
                const button = findChild(group, "foldButton")
                waitUntilArranged(button)
                scrollTo(button)
                mouseClick(button)
                verify(!group.open)
                unfold(name)
            }
        }

        function test_watchedVideo() {
            const panel = addVideo()
            const button = findChild(screen, "notWatchedButton")
            verify(button.visible)
            const before = button.text
            replay.seek(panel.video.startS + 1)
            tryVerify(() => panel.video.atCursor)
            replay.togglePlaying()
            tryVerify(() => findChild(screen, "watchedLines").count === 1, 8000)
            replay.togglePlaying()
            tryVerify(() => button.text !== before)

            openCoverageTab()
            flightNotes.filming = FlightNotes.OnlyWatched
            verify(findChild(screen, "onlyWatchedNote").visible)
            tryVerify(() => !coverageCheck.busy && coverageCheck.detailedM2 + coverageCheck.coarseM2 > 0)
            verify(coverageCheck.notWatchedM2 > 0)
            verify(findChild(screen, "notWatchedRow").visible)

            const watchedUntilS = panel.watched.spans[0].endS
            replay.seek(panel.video.startS + 1)
            clickItem("notWatchedButton")
            verify(replay.positionS >= watchedUntilS - 0.1)
            flightNotes.filming = FlightNotes.NotChosen

            // Everything can be watched once more.
            choose("forgetWatched")
            const overlay = screen.Overlay.overlay
            tryVerify(() => findChild(overlay, "confirmForgetButton") !== null)
            const confirm = findChild(overlay, "confirmForgetButton")
            waitUntilArranged(confirm)
            compare(panel.watched.spans.length, 1)
            mouseClick(confirm)
            compare(panel.watched.spans.length, 0)
            compare(button.text, "Not watched: 100%")
            verify(!panel.watched.any)
            verify(!findChild(panel, "forgetWatchedButton").enabled)

            // At the end the button stays and says so.
            drone.watchAll(panel.video)
            compare(button.text, "All watched")
            verify(button.visible && !button.enabled)
            verify(panel.watched.any)
            panel.watched.clearAll()
            verify(!panel.watched.any)
        }

        function test_videoIsMovedByHand() {
            const panel = addVideo()
            const box = findChild(panel, "videoStartBox")
            compare(box.displayText, "300.0")
            box.forceActiveFocus()
            keyClick(Qt.Key_Up)
            fuzzyCompare(panel.video.startS, 300.1, 0.01)
            compare(panel.video.alignment, FlightVideo.ByHand)
            clickItem("alignAgainButton")
            fuzzyCompare(panel.video.startS, 300, 0.01)
            compare(box.displayText, "300.0")
            panel.video.close()
        }

        function test_videoIsTheFlight() {
            replay.open(drone.surveyVideo())
            tryCompare(replay, "loading", false)
            verify(replay.loaded)
            const panel = findChild(screen, "videoPanel")
            verify(panel.visible)
            tryVerify(() => panel.player.loaded)
            verify(!findChild(panel, "removeVideoButton").enabled)
            tryVerify(() => panel.player.pictureSize.width > 0)
            openCoverageTab()
            unfold("cameraGroup")
            verify(!findChild(screen, "sizeBox").visible)
            compare(findChild(screen, "videoSizeNote").text, "320 x 180, from the video")
            compare(coverageCheck.imageWidthPx, 3840) // the own setting is kept
        }

        function test_mapPanel() {
            const box = openMapPanel()
            mouseClick(box)
            verify(!options.coverageVisible)
            keyClick(Qt.Key_Space) // the panel does not take the keyboard
            verify(replay.playing)

            const legend = findChild(screen, "trackLegend")
            verify(!legend.visible)
            options.trackColorBy = TrackColors.Altitude
            verify(legend.visible)

            clickItem("mapButton")
            tryVerify(() => !box.visible)
        }

        function test_groundHeightsFromTheInternet() {
            openMapPanel()
            const overlay = screen.Overlay.overlay
            mouseClick(findChild(overlay, "elevationButton"))
            tryVerify(() => findChild(overlay, "heightsFromInternetBox") !== null)
            const box = findChild(overlay, "heightsFromInternetBox")
            waitUntilArranged(box)
            verify(!box.checked)
            const flat = findChild(overlay, "elevationState").text
            mouseClick(box)
            verify(options.heightsFromInternet)
            verify(findChild(overlay, "elevationState").text !== flat)

            // A chosen folder comes first.
            options.elevationFolder = "D:/heights"
            verify(!box.visible)
            compare(options.elevationSource, "D:/heights")
            mouseClick(findChild(overlay, "flatGroundButton"))
            verify(box.checked)
            mouseClick(box)
            compare(options.elevationSource, "")
        }

        function test_mapServer() {
            openMapPanel()
            const overlay = screen.Overlay.overlay
            mouseClick(findChild(overlay, "serverButton"))
            tryVerify(() => findChild(overlay, "tileUrlField") !== null)
            const url = findChild(overlay, "tileUrlField")
            const save = findChild(overlay, "saveServerButton")
            tryVerify(() => url.activeFocus)

            url.text = "https://example.com/tiles.png"
            verify(findChild(overlay, "tileUrlProblem").visible)
            verify(!save.enabled)

            url.text = "http://127.0.0.1:9/{z}/{x}/{y}.png"
            findChild(overlay, "creditField").text = "Our own tiles"
            waitUntilArranged(save)
            mouseClick(save)
            compare(options.tileUrl, "http://127.0.0.1:9/{z}/{x}/{y}.png")
            compare(findChild(screen, "attribution").text, "Our own tiles")

            options.tileUrl = ""
            verify(findChild(screen, "attribution").text.includes("OpenStreetMap"))
        }

        function test_eventMarkIsNotAPlace() {
            const event = replay.events[1]
            const point = findChild(screen, "flightMap").map.fromCoordinate(event.coordinate, false)
            mouseClick(findChild(screen, "flightMap"), point.x, point.y)
            compare(replay.positionS, event.timeS)
            verify(!coverageCheck.place.coordinate.isValid)
        }

        function test_cameraIsEntered() {
            openCoverageTab()
            // The log says where the camera looked, so there is nothing to ask at first.
            verify(!findChild(screen, "cameraGroup").open)
            unfold("cameraGroup")
            const size = findChild(screen, "sizeBox")
            waitUntilArranged(size)
            mouseClick(size, 20, size.height / 2)
            size.selectAll()
            for (const key of "1920x1080")
                keyClick(key)
            keyClick(Qt.Key_Return)
            compare(coverageCheck.imageWidthPx, 1920)
            compare(coverageCheck.imageHeightPx, 1080)
            size.applyText("nonsense")
            compare(coverageCheck.imageWidthPx, 1920)
            compare(size.editText, "1920 x 1080")
            coverageCheck.imageWidthPx = 3840
            coverageCheck.imageHeightPx = 2160
            compare(size.editText, "3840 x 2160")

            // After Enter the keys control the playback again.
            keyClick(Qt.Key_Right)
            compare(replay.positionS, 5)
        }
    }
}
