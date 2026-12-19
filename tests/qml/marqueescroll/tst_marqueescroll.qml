import QtQuick
import QtTest
import "../../../src/qml/components/timeline"

Item {
    width: 800
    height: 300

    Flickable {
        id: flick
        width: 800
        height: 300
        contentWidth: 2000
        contentHeight: 1000
    }

    QtObject {
        id: fakePanel
        property bool marqueeActive: false
        property int updates: 0
        function updateMarquee() { updates++ }
        function dragEdgeScroll(dx, dy) {
            flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX + dx))
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY + dy))
        }
    }

    TimelineMarqueeScroll {
        id: scroller
        panel: fakePanel
        view: flick
        headerHeight: 40
    }

    TestCase {
        name: "MarqueeScroll"
        when: windowShown

        function init() {
            fakePanel.marqueeActive = false
            flick.contentX = 0
            flick.contentY = 0
            fakePanel.updates = 0
            scroller.gain = 22
            scroller.maxSpeed = 2400
        }

        function drag(from, to) {
            scroller.press(Qt.point(from.x, from.y))
            scroller.pointer = Qt.point(to.x, to.y)
            fakePanel.marqueeActive = true
        }

        function test_belowTheViewScrollsDownAndTellsThePanel() {
            drag(Qt.point(400, 100), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 50)
            verify(fakePanel.updates > 0)
            compare(flick.contentX, 0)
        }

        function test_overTheRulerScrollsUp() {
            flick.contentY = 500
            drag(Qt.point(400, 200), Qt.point(400, 10))
            tryVerify(() => flick.contentY < 450)
        }

        function test_rightEdgeScrollsRight() {
            drag(Qt.point(400, 100), Qt.point(795, 100))
            tryVerify(() => flick.contentX > 50)
            compare(flick.contentY, 0)
        }

        function test_middleStaysPut() {
            drag(Qt.point(300, 100), Qt.point(500, 200))
            wait(100)
            compare(flick.contentX, 0)
            compare(flick.contentY, 0)
        }

        function test_startedOnTheBottomRowWaitsForAMoveDown() {
            drag(Qt.point(300, 285), Qt.point(500, 285))
            wait(100)
            compare(flick.contentY, 0)
            scroller.pointer = Qt.point(500, 295)
            tryVerify(() => flick.contentY > 0)
        }

        function test_releaseStops() {
            drag(Qt.point(400, 100), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 0)
            fakePanel.marqueeActive = false
            const at = flick.contentY
            wait(100)
            compare(flick.contentY, at)
        }

        // Filmora starts at once: no hold at the edge before the first pixel moves.
        function test_startsAtOnceWithNoHold() {
            drag(Qt.point(400, 100), Qt.point(400, 340))
            wait(120)
            verify(flick.contentY > 10)
        }

        // The speed is the pointer's depth into the band times the gain, about 22 px/s a pixel.
        function test_speedIsProportionalToDepth() {
            compare(scroller.speed(0), 0)
            compare(scroller.speed(10), 10 * scroller.gain)
            compare(scroller.speed(scroller.edge), scroller.edge * scroller.gain)
            compare(scroller.speed(40), 40 * scroller.gain)
            // About what Filmora measures: 440 px/s at the edge of the tracks.
            verify(Math.abs(scroller.speed(scroller.edge) - 440) < 40)
            compare(scroller.speed(100000), scroller.maxSpeed)
        }

        function test_furtherOutIsFaster() {
            const edge = scroller.axisSpeed(290, 100, 40, 300)
            const outside = scroller.axisSpeed(340, 100, 40, 300)
            verify(edge > 0)
            verify(outside > edge)
            compare(scroller.axisSpeed(150, 100, 40, 300), 0)
            verify(scroller.axisSpeed(10, 200, 40, 300) < 0)
        }

        // Just touching the band creeps: 3 px in is about 66 px/s, so a quarter second moves ~17 px.
        function test_aBrushOfTheEdgeOnlyCreeps() {
            drag(Qt.point(400, 100), Qt.point(400, 283))
            wait(250)
            verify(flick.contentY > 0)
            verify(flick.contentY < 40)
        }

        // Well outside the view the same quarter second covers far more than at the band's edge.
        function test_farOutsideRunsFast() {
            drag(Qt.point(400, 100), Qt.point(400, 360))
            wait(250)
            verify(flick.contentY > 150)
        }

        function test_backToTheMiddleStopsAtOnce() {
            drag(Qt.point(400, 100), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 0)
            scroller.pointer = Qt.point(400, 150)
            wait(60)
            const at = flick.contentY
            wait(100)
            compare(flick.contentY, at)
        }

        function test_swingingToTheOtherEdgeReversesAtOnce() {
            flick.contentY = 500
            drag(Qt.point(400, 150), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 500)
            scroller.pointer = Qt.point(400, 10)
            tryVerify(() => flick.contentY < 500)
        }

        function test_aStalledFrameDoesNotLeap() {
            drag(Qt.point(400, 100), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 0)
            scroller.lastTick = Date.now() - 5000
            const before = flick.contentY
            scroller.tick()
            // The pointer is 60 px into the band: speed(60) px/s for the capped 50 ms (66 px), not
            // for the 5000 ms of the stall (6600 px).
            const cap = scroller.speed(60) * 0.05
            verify(flick.contentY - before <= cap + 1)
        }
    }
}
