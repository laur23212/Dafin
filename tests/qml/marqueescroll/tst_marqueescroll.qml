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
            // The real hold is 1.5 s; shortened so the tests stay quick.
            scroller.holdDelay = 150
            scroller.rampTime = 150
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

        function test_furtherOutIsFaster() {
            verify(scroller.step(60) > scroller.step(5))
            compare(scroller.step(1000), 5)
        }

        function test_easeCurveHoldsThenRampsUp() {
            scroller.holdDelay = 1500
            scroller.rampTime = 1000
            compare(scroller.ease(0), 0)
            compare(scroller.ease(1499), 0)
            compare(scroller.ease(1500), scroller.rampStart)
            verify(scroller.ease(2000) > scroller.ease(1600))
            compare(scroller.ease(2500), 1)
            compare(scroller.ease(60000), 1)
        }

        function test_nothingMovesUntilTheHoldDelayPasses() {
            scroller.holdDelay = 400
            drag(Qt.point(400, 100), Qt.point(400, 340))
            wait(200)
            compare(flick.contentY, 0)
            tryVerify(() => flick.contentY > 0)
        }

        function test_leavingTheEdgeStartsTheHoldOver() {
            scroller.holdDelay = 400
            drag(Qt.point(400, 100), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 0)
            scroller.pointer = Qt.point(400, 150)
            wait(60)
            compare(scroller.heldSince, 0)
            const at = flick.contentY
            scroller.pointer = Qt.point(400, 340)
            wait(150)
            compare(flick.contentY, at)
            tryVerify(() => flick.contentY > at)
        }

        function test_swingingToTheOtherEdgeStartsTheHoldOver() {
            scroller.holdDelay = 400
            flick.contentY = 500
            drag(Qt.point(400, 150), Qt.point(400, 340))
            tryVerify(() => flick.contentY > 500)
            scroller.pointer = Qt.point(400, 10)
            wait(150)
            const at = flick.contentY
            wait(100)
            compare(flick.contentY, at)
            tryVerify(() => flick.contentY < at)
        }

        function test_aBrushOfTheEdgeDoesNotRunAway() {
            scroller.holdDelay = 400
            drag(Qt.point(400, 100), Qt.point(400, 340))
            wait(150)
            scroller.pointer = Qt.point(400, 150)
            wait(100)
            compare(flick.contentY, 0)
        }
    }
}
