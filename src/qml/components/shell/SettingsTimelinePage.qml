import QtQuick
import Drift

SettingsPage {
    id: page

    pageId: "timeline"
    title: qsTr("Timeline")

    SettingsGroupHeader {
        text: qsTr("Scrolling")
        available: !Theme.touchUi
        query: page.query
    }

    SettingsRow {
        title: qsTr("Mouse wheel scrolls")
        searchId: "timeline-mouse-wheel-scrolls"
        description: qsTr("What the mouse wheel moves on the timeline. Hold Shift for the other direction; middle-click drag also pans.")
        keywords: "scroll wheel pan horizontal vertical invert direction mouse"
        available: !Theme.touchUi
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            model: [
                { id: false, label: qsTr("Tracks (up and down)") },
                { id: true,  label: qsTr("Time (left and right)") }
            ]
            currentIndex: EditorState.preferences.invertTimelineScroll ? 1 : 0
            onActivated: EditorState.preferences.invertTimelineScroll = currentIndex === 1
        }
    }

    // Dafin: size and look of the bar you drag to move along the timeline.
    SettingsRow {
        title: qsTr("Scrollbar look")
        searchId: "timeline-scrollbar-look"
        description: qsTr("How the timeline's horizontal scrollbar is drawn. Classic is the thin bar of Dafin 5.1.0.")
        keywords: "scrollbar scroll bar color colour accent grip style drag handle visible"
        available: !Theme.touchUi
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            model: [
                { id: "classic", label: qsTr("Classic") },
                { id: "accent",  label: qsTr("Accent color") },
                { id: "grip",    label: qsTr("Accent color with grip lines") }
            ]
            currentIndex: Math.max(0, ["classic", "accent", "grip"].indexOf(
                              EditorState.preferences.timelineScrollBarStyle))
            onActivated: (index) => EditorState.preferences.timelineScrollBarStyle = model[index].id
        }
    }

    SettingsRow {
        title: qsTr("Scrollbar size")
        searchId: "timeline-scrollbar-size"
        description: qsTr("Height of the timeline's horizontal scrollbar. Small is the size of Dafin 5.1.0.")
        keywords: "scrollbar scroll bar height thickness bigger larger small drag handle"
        available: !Theme.touchUi
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            model: [
                { id: 12, label: qsTr("Small") },
                { id: 18, label: qsTr("Medium") },
                { id: 23, label: qsTr("Large") },
                { id: 30, label: qsTr("Extra large") }
            ]
            currentIndex: Math.max(0, [12, 18, 23, 30].indexOf(
                              EditorState.preferences.timelineScrollBarHeight))
            onActivated: (index) => EditorState.preferences.timelineScrollBarHeight = model[index].id
        }
    }

    SettingsRow {
        title: qsTr("Scrollbar preview")
        keywords: "scrollbar scroll bar"
        stacked: true
        available: !Theme.touchUi
        query: page.query

        TimelineScrollBar {
            width: parent.width
            size: 0.25
        }
    }

    SettingsGroupHeader {
        text: qsTr("Editing")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Auto-crossfade overlapping clips")
        searchId: "timeline-auto-crossfade"
        description: qsTr("When a move creates an overlap with a neighbouring clip on the same track, add a crossfade across it.")
        keywords: "transition dissolve overlap"
        query: page.query

        ThemedSwitch {
            checked: EditorState.preferences.autoCrossfadeOverlaps
            onToggled: EditorState.preferences.autoCrossfadeOverlaps = checked
        }
    }

    SettingsRow {
        title: qsTr("Keep tracks packed together")
        searchId: "timeline-keep-tracks-packed"
        description: qsTr("Keeps titles, stickers and pictures right above the video instead of rows away from it. After an edit, a clip with more than one empty row under it moves down to what it stands on, and rows left empty go. Clips of different kinds can share a row, and the picture does not change. Locked, hidden and named rows are left as they are.")
        keywords: "empty tracks gaps stack compact close filmora titles stickers together settle"
        query: page.query

        ThemedSwitch {
            checked: EditorState.preferences.keepTracksPacked
            onToggled: EditorState.preferences.keepTracksPacked = checked
        }
    }

    SettingsRow {
        title: qsTr("Auto-select clip under playhead")
        searchId: "timeline-auto-select-clip"
        description: qsTr("Select the clip under the playhead as the playhead moves.")
        keywords: "locate follow select"
        query: page.query

        ThemedSwitch {
            checked: EditorState.preferences.autoSelectUnderPlayhead
            onToggled: EditorState.preferences.autoSelectUnderPlayhead = checked
        }
    }

    SettingsRow {
        title: qsTr("Show cut tool hint")
        searchId: "timeline-cut-tool-hint"
        description: qsTr("A one-line hint in the timeline toolbar while the cut or trim tool is on. It never covers the timeline.")
        keywords: "blade razor scissors instructions tip help split trim"
        query: page.query

        ThemedSwitch {
            checked: EditorState.preferences.cutToolHintVisible
            onToggled: EditorState.preferences.cutToolHintVisible = checked
        }
    }

    // Dafin: Filmora-style room above the top track and below the bottom one.
    SettingsRow {
        title: qsTr("Empty rows above and below the tracks")
        searchId: "timeline-spare-rows"
        description: qsTr("Empty space kept above the top track and below the bottom one, so you can start a drag-select in it and sweep over every clip. A clip dropped there gets a new track. 0 turns it off.")
        keywords: "marquee box select drag selection space headroom room lanes rows tracks empty filmora"
        query: page.query

        ThemedNumberField {
            id: spareRowsField
            width: Theme.c.settingsRow.controlWidth / 2
            from: 0
            to: 8
            step: 1
            decimals: 0
            onEdited: (v) => EditorState.preferences.timelineSpareRows = Math.round(v)
        }

        Binding {
            target: spareRowsField
            property: "value"
            value: EditorState.preferences.timelineSpareRows
        }
    }

    SettingsRow {
        title: qsTr("Auto keyframes")
        searchId: "timeline-auto-keyframes"
        description: qsTr("Dragging a slider also creates keyframes.")
        keywords: "keyframe animate record"
        query: page.query

        ThemedSwitch {
            checked: EditorState.autoKeyEnabled
            onToggled: EditorState.autoKeyEnabled = checked
        }
    }

    SettingsRow {
        title: qsTr("Loop work area")
        searchId: "timeline-loop-work-area"
        description: qsTr("Playback repeats between the work area in and out points.")
        keywords: "repeat in out"
        query: page.query

        ThemedSwitch {
            checked: EditorState.loopWorkAreaEnabled
            onToggled: EditorState.loopWorkAreaEnabled = checked
        }
    }

    SettingsGroupHeader {
        text: qsTr("Defaults")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Still image duration")
        searchId: "timeline-still-image-duration"
        description: qsTr("Length of images and stills when added to the timeline.")
        keywords: "image photo picture length"
        query: page.query

        ThemedNumberField {
            id: stillDurationField
            width: Theme.c.settingsRow.controlWidth / 2
            from: 0.5
            to: 60
            step: 0.5
            decimals: 1
            unit: "s"
            onEdited: (v) => EditorState.preferences.stillDurationSeconds = v
        }

        // A plain value binding is dropped once the field writes its own edit back.
        Binding {
            target: stillDurationField
            property: "value"
            value: EditorState.preferences.stillDurationSeconds
        }
    }

    SettingsRow {
        title: qsTr("Transition length")
        searchId: "timeline-transition-length"
        description: qsTr("Length of new transitions dropped between clips.")
        keywords: "crossfade duration seconds"
        query: page.query

        ThemedNumberField {
            id: transitionDurationField
            width: Theme.c.settingsRow.controlWidth / 2
            from: 0.1
            to: 5.0
            step: 0.1
            decimals: 1
            unit: "s"
            onEdited: (v) => EditorState.preferences.transitionDurationSeconds = v
        }

        Binding {
            target: transitionDurationField
            property: "value"
            value: EditorState.preferences.transitionDurationSeconds
        }
    }

    SettingsGroupHeader {
        text: qsTr("Panels")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Show timeline overview")
        searchId: "timeline-show-overview"
        description: qsTr("A minimap of the whole project. Click or drag it to jump the view.")
        keywords: "minimap navigator"
        query: page.query

        ThemedSwitch {
            checked: EditorState.preferences.timelineOverviewVisible
            onToggled: EditorState.preferences.timelineOverviewVisible = checked
        }
    }

    SettingsRow {
        title: qsTr("Show audio mixer")
        searchId: "timeline-show-audio-mixer"
        description: qsTr("Show the audio mixer strip beside the timeline.")
        keywords: "volume levels strip"
        query: page.query

        ThemedSwitch {
            checked: EditorState.preferences.audioMixerVisible
            onToggled: EditorState.preferences.audioMixerVisible = checked
        }
    }
}
