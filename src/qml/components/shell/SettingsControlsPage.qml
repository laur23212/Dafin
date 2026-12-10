import QtQuick
import Drift

// Dafin: how the mouse and keyboard behave on the preview. Every choice is one entry of
// EditorState.preferences.controls (PreferencesController::controlChoices); the first value of
// each is the default, and it is how Filmora behaves.
SettingsPage {
    id: page

    pageId: "controls"
    title: qsTr("Controls")

    readonly property var controls: EditorState.preferences.controls
    function set(key, value) { EditorState.preferences.setControl(key, value) }
    function indexOf(model, key) {
        for (var i = 0; i < model.length; ++i) {
            if (model[i].id === page.controls[key])
                return i
        }
        return 0
    }

    // The three text-click choices that add up to a named style.
    readonly property var textStyles: [
        { id: "filmora", label: qsTr("Filmora"), click: "select", dbl: "all" },
        { id: "earlier", label: qsTr("Click edits a selected title"), click: "caret", dbl: "all" },
        { id: "word", label: qsTr("Word processor"), click: "caret", dbl: "word" }
    ]
    readonly property string textStyle: {
        for (const st of page.textStyles) {
            if (st.click === page.controls.textClickSelected && st.dbl === page.controls.textDoubleClick)
                return st.id
        }
        return "custom"
    }

    SettingsGroupHeader {
        text: qsTr("Text on the preview")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Text click style")
        searchId: "controls-text-style"
        description: qsTr("Filmora: the first click on a title selects its box, dragging moves it, a double-click edits with all the words selected, then a click puts the caret where it lands and a click outside leaves the edit. The other styles change what a click on an already selected title does. Fine-tune each click below.")
        keywords: "text title click double click select all caret pointer mouse filmora edit"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: page.textStyles.concat(page.textStyle === "custom" ? [{ id: "custom", label: qsTr("Custom") }] : [])
            currentIndex: {
                for (var i = 0; i < model.length; ++i) {
                    if (model[i].id === page.textStyle)
                        return i
                }
                return 0
            }
            onActivated: {
                const st = page.textStyles.find(x => x.id === model[currentIndex].id)
                if (!st)
                    return
                page.set("textClickSelected", st.click)
                page.set("textDoubleClick", st.dbl)
            }
        }
    }

    SettingsRow {
        title: qsTr("Click on a selected title")
        searchId: "controls-text-click-selected"
        description: qsTr("A single click on a title that is already selected, without dragging.")
        keywords: "text title single click selected caret edit"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "select", label: qsTr("Keep it selected") },
                { id: "caret", label: qsTr("Edit, caret where I click") }
            ]
            currentIndex: page.indexOf(model, "textClickSelected")
            onActivated: page.set("textClickSelected", model[currentIndex].id)
        }
    }

    SettingsRow {
        title: qsTr("Double-click on a title")
        searchId: "controls-text-double-click"
        description: qsTr("Starts editing, even when the title was not selected. Inside an edit, a double-click does the same.")
        keywords: "text title double click select all word caret edit"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "all", label: qsTr("Select all the words") },
                { id: "caret", label: qsTr("Caret where I click") },
                { id: "word", label: qsTr("Select the word") }
            ]
            currentIndex: page.indexOf(model, "textDoubleClick")
            onActivated: page.set("textDoubleClick", model[currentIndex].id)
        }
    }

    SettingsRow {
        title: qsTr("Text follows its box")
        searchId: "controls-text-resize-fit"
        description: qsTr("Dragging any handle of a title makes its letters grow or shrink to fit the box, as in Filmora. Off: only the corners scale the letters and the sides re-wrap the words.")
        keywords: "text title resize handle box fit scale font size wrap"
        query: page.query

        ThemedSwitch {
            checked: page.controls.textResizeFit !== "off"
            onToggled: page.set("textResizeFit", checked ? "on" : "off")
        }
    }

    SettingsGroupHeader {
        text: qsTr("Preview")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Delete removes the selected box")
        searchId: "controls-preview-delete"
        description: qsTr("Delete (and Backspace) on a box in the preview removes the selection, as on the timeline. It never acts while you are typing in a title. The mouse wheel on the timeline has its own choice under Timeline.")
        keywords: "delete backspace remove selected element preview key"
        query: page.query

        ThemedSwitch {
            checked: page.controls.previewDelete !== "off"
            onToggled: page.set("previewDelete", checked ? "on" : "off")
        }
    }

    SettingsRow {
        title: qsTr("Snap to guides and edges")
        searchId: "controls-move-snap"
        description: qsTr("Boxes stick to the guides, the picture's edges and each other while you move or resize them. Hold Ctrl to do the opposite while you drag.")
        keywords: "snap magnet guides align edges move resize ctrl"
        query: page.query

        ThemedSwitch {
            checked: page.controls.moveSnap !== "off"
            onToggled: page.set("moveSnap", checked ? "on" : "off")
        }
    }

    SettingsRow {
        title: qsTr("Snap rotation to round angles")
        searchId: "controls-rotate-snap"
        description: qsTr("Turning a box clicks onto 0°, 45°, 90° and so on. Hold Ctrl to do the opposite while you turn.")
        keywords: "snap rotate rotation angle degrees ctrl"
        query: page.query

        ThemedSwitch {
            checked: page.controls.rotateSnap !== "off"
            onToggled: page.set("rotateSnap", checked ? "on" : "off")
        }
    }

    SettingsRow {
        title: qsTr("Corner handles keep proportions")
        searchId: "controls-resize-ratio"
        description: qsTr("Which boxes keep their shape when you drag a corner. Hold Shift to do the opposite while you drag.")
        keywords: "resize corner aspect ratio proportions stretch shift lock footage"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "footage", label: qsTr("Video clips only") },
                { id: "all", label: qsTr("Every box") },
                { id: "none", label: qsTr("Never") }
            ]
            currentIndex: page.indexOf(model, "resizeRatio")
            onActivated: page.set("resizeRatio", model[currentIndex].id)
        }
    }

    SettingsRow {
        title: qsTr("Arrow key step")
        searchId: "controls-nudge-step"
        description: qsTr("How far an arrow key moves the selected box, in pixels. Shift moves ten times as far.")
        keywords: "arrow keys nudge move pixels step shift"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "1", label: qsTr("1 pixel") },
                { id: "2", label: qsTr("2 pixels") },
                { id: "5", label: qsTr("5 pixels") },
                { id: "10", label: qsTr("10 pixels") }
            ]
            currentIndex: page.indexOf(model, "nudgeStep")
            onActivated: page.set("nudgeStep", model[currentIndex].id)
        }
    }

    SettingsGroupHeader {
        text: qsTr("Cameras")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Look around 360° video")
        searchId: "controls-look-360"
        description: Theme.platformShortcutText(qsTr("Drag: a drag on empty picture looks around. Alt + drag: looks from anywhere, even over a title (some Linux desktops use Alt + drag to move windows; pick Drag there, or use middle-drag)."))
        keywords: "360 vr panorama look around drag alt mouse camera"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "both", label: qsTr("Drag or Alt + drag") },
                { id: "drag", label: qsTr("Drag only") },
                { id: "alt", label: qsTr("Alt + drag only") }
            ]
            currentIndex: page.indexOf(model, "look360")
            onActivated: page.set("look360", model[currentIndex].id)
        }
    }

    SettingsRow {
        title: qsTr("Pilot camera: look")
        searchId: "controls-pilot-look"
        description: qsTr("How a drag on the picture turns the Pilot's camera while it flies. Alt + drag only leaves a plain drag free, so it cannot turn the camera by accident.")
        keywords: "pilot camera keyframe fly look drag alt mouse"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "both", label: qsTr("Drag or Alt + drag") },
                { id: "drag", label: qsTr("Drag only") },
                { id: "alt", label: qsTr("Alt + drag only") }
            ]
            currentIndex: page.indexOf(model, "pilotLook")
            onActivated: page.set("pilotLook", model[currentIndex].id)
        }
    }

    SettingsGroupHeader {
        text: qsTr("Reset")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Reset controls")
        searchId: "controls-reset"
        description: qsTr("Back to the defaults, which follow Filmora.")
        keywords: "reset default restore controls mouse"
        query: page.query

        ThemedButton {
            variant: "secondary"
            text: qsTr("Reset to Filmora")
            onClicked: EditorState.preferences.resetControls()
        }
    }
}
