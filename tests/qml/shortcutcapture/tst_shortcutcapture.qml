import QtQuick
import QtQuick.Controls.Basic
import QtTest
import Drift

// Shortcut recording must not leak a held key's autorepeat out to global shortcuts once
// the capture that key ended has already finished
// (src/qml/components/shell/ShortcutCaptureField.qml).
//
// The bug: holding Delete down while recording a shortcut cleared the binding on the
// first key-press event and immediately stopped capturing; after that nothing claimed
// Delete's later (autorepeat) press events, so they fell through to whatever Delete is
// bound to elsewhere — one unintended timeline clip deletion per autorepeat event while
// the key stayed down.
Item {
    id: win; width: 200; height: 60

    ShortcutCaptureField {
        id: field
        actionId: "save"
        shortcut: "Ctrl+S"
    }

    // A second focusable item to blur the field onto, for the focus-loss test.
    Rectangle { id: other; width: 10; height: 10; focus: false }

    TestCase {
        name: "ShortcutCaptureField"; when: windowShown

        function init() {
            field.capturing = false
            field.suppressUntilRelease = false
            EditorState.setShortcutCalls = 0
            EditorState.lastActionId = ""
            EditorState.lastChord = ""
            EditorState.clashResult = ""
        }

        function test_heldDeleteWhileRecordingIsSwallowedAfterClear() {
            field.arm()
            verify(field.capturing)

            // First Delete: clears the binding, ends capture, arms the suppress flag.
            keyPress(Qt.Key_Delete)
            verify(!field.capturing)
            verify(field.suppressUntilRelease)
            compare(EditorState.setShortcutCalls, 1)
            compare(EditorState.lastActionId, "save")
            compare(EditorState.lastChord, "")

            // The key is still physically down: further press events arrive with no
            // release in between (what autorepeat looks like from here). None of them
            // may call setShortcut again or do anything else observable.
            keyPress(Qt.Key_Delete)
            keyPress(Qt.Key_Delete)
            keyPress(Qt.Key_Delete)
            compare(EditorState.setShortcutCalls, 1)
            verify(!field.capturing)
            verify(field.suppressUntilRelease)

            // Physical release: the field stops swallowing and is ready for the next capture.
            keyRelease(Qt.Key_Delete)
            verify(!field.suppressUntilRelease)
        }

        function test_shortDeleteClearsNormally() {
            field.arm()
            keyClick(Qt.Key_Delete)
            compare(EditorState.setShortcutCalls, 1)
            compare(EditorState.lastChord, "")
            verify(!field.capturing)
            verify(!field.suppressUntilRelease)
        }

        function test_modifierOnlyDoesNotBind() {
            field.arm()
            keyClick(Qt.Key_Shift, Qt.ShiftModifier)
            compare(EditorState.setShortcutCalls, 0)
            verify(field.capturing)
        }

        function test_escapeCancelsAndAlsoSuppressesTheHeldKey() {
            field.arm()
            keyPress(Qt.Key_Escape)
            verify(!field.capturing)
            verify(field.suppressUntilRelease)
            keyPress(Qt.Key_Escape)
            compare(EditorState.setShortcutCalls, 0)
            keyRelease(Qt.Key_Escape)
            verify(!field.suppressUntilRelease)
        }

        function test_completedChordSuppressesRepeatOfItsOwnKey() {
            field.arm()
            keyPress(Qt.Key_S, Qt.ControlModifier)
            compare(EditorState.setShortcutCalls, 1)
            compare(EditorState.lastActionId, "save")
            verify(!field.capturing)
            verify(field.suppressUntilRelease)
            keyPress(Qt.Key_S, Qt.ControlModifier)
            compare(EditorState.setShortcutCalls, 1)
            keyRelease(Qt.Key_S, Qt.ControlModifier)
            verify(!field.suppressUntilRelease)
        }

        // Defensive case: a release event lost somehow (e.g. OS-level focus change mid
        // press) must not permanently brick the field.
        function test_armResetsAStuckSuppressFlag() {
            field.suppressUntilRelease = true
            field.arm()
            verify(!field.suppressUntilRelease)
            verify(field.capturing)
        }

        function test_blurMidCaptureDoesNotLatchSuppressForever() {
            field.arm()
            verify(field.capturing)
            other.forceActiveFocus()
            tryVerify(() => !field.capturing)
            verify(!field.suppressUntilRelease)
            // The field must still be usable afterwards.
            field.arm()
            verify(field.capturing)
        }
    }
}
