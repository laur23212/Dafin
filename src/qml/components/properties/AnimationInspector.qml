import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift
// Filmora-style Animation: In / Out / Loop tabs, category chips and a gallery of tiles that play
// on hover (ClipAnimTile). Fade is one kind among slide / zoom / pop — same duration + style
// (Linear / Smooth / Natural / Custom). Loop runs over the whole clip, one period at a time.
Item {
    id: root

    property int clipDataRevision: 0
    readonly property var clipData: {
        void clipDataRevision
        return EditorState.selectedClipData
    }
    readonly property bool hasSelection: !!clipData && Object.keys(clipData).length > 0
    readonly property string clipKind: hasSelection ? (clipData.kind || "") : ""
    readonly property bool supportsBodyAnim: clipKind === "video" || clipKind === "image"
                                             || clipKind === "shape" || clipKind === "text"
                                             || clipKind === "vector" || clipKind === "pdf"
                                             || clipKind === "composite"
    readonly property bool supportsFade: supportsBodyAnim || clipKind === "audio"

    readonly property var animIn: {
        void clipDataRevision
        return (clipData && clipData.animIn)
               ? clipData.animIn
               : { kind: "none", duration: 0.5, curve: "smooth" }
    }
    readonly property var animOut: {
        void clipDataRevision
        return (clipData && clipData.animOut)
               ? clipData.animOut
               : { kind: "none", duration: 0.5, curve: "smooth" }
    }
    readonly property var animLoop: {
        void clipDataRevision
        return (clipData && clipData.animLoop)
               ? clipData.animLoop
               : { kind: "none", duration: 1.0, strength: 1.0 }
    }

    // Gallery state: which tab, which chip. Survives selection changes like the Text tab's.
    property string slot: "in"
    property string category: ""
    // Dafin: the gallery search. It looks across every chip of the tab, so a name known in advance
    // is one search away instead of a trawl through the categories.
    property string searchQuery: ""
    readonly property string searchNeedle: searchQuery.trim().toLowerCase()
    readonly property string slotKey: slot === "in" ? "animIn" : (slot === "out" ? "animOut" : "animLoop")
    readonly property var slotData: slot === "in" ? animIn : (slot === "out" ? animOut : animLoop)
    readonly property var kinds: EditorState.clipAnimationKinds(slot)
    readonly property var categories: EditorState.clipAnimationCategories(slot)
    // The words a tile answers to: its label, its id split into words, its category's label and
    // the extra words the engine lists for it (AppController::clipAnimationKinds).
    function tileMatches(k, needle) {
        const cat = root.categories.find(c => c.id === k.category)
        const haystack = [k.label, (k.id || "").replace(/([a-z])([A-Z0-9])/g, "$1 $2"),
                          cat ? cat.label : "", k.keywords || ""].join(" ").toLowerCase()
        return needle.split(/\s+/).every(word => haystack.indexOf(word) >= 0)
    }
    readonly property var visibleKinds: {
        if (root.searchNeedle.length > 0)
            return root.kinds.filter(k => root.tileMatches(k, root.searchNeedle))
        return root.category.length === 0 ? root.kinds : root.kinds.filter(k => k.category === root.category)
    }
    // None stays first when browsing; a search shows only what matches.
    readonly property var tileModel: root.searchNeedle.length > 0
                                     ? root.visibleKinds
                                     : [{ "id": "", "label": qsTr("None") }].concat(root.visibleKinds)

    height: column.height
    implicitHeight: column.height

    function setAnim(which, patch) {
        EditorState.setClipAnimation(EditorState.selectedTrack, EditorState.selectedClip, which, patch)
    }

    function pick(kind) {
        root.setAnim(root.slotKey, { kind: kind.length > 0 ? kind : "none" })
    }

    function setStyle(which, curve, handles) {
        const patch = { curve: curve }
        if (handles.length === 4)
            patch.handles = handles
        root.setAnim(which, patch)
        if (curve === "custom")
            ShellBridge.main.openFadeCurve(EditorState.selectedTrack, EditorState.selectedClip)
    }

    function refreshFields() {
        if (root.supportsBodyAnim) {
            if (animInDurationField && !animInDurationField.activeFocus)
                animInDurationField.value = root.animIn.duration || 0.5
            if (animOutDurationField && !animOutDurationField.activeFocus)
                animOutDurationField.value = root.animOut.duration || 0.5
            if (loopPeriodField && !loopPeriodField.activeFocus)
                loopPeriodField.value = root.animLoop.duration || 1.0
            if (loopStrengthField && !loopStrengthField.activeFocus)
                loopStrengthField.value = Math.round((root.animLoop.strength === undefined ? 1 : root.animLoop.strength) * 100)
        }
        if (root.clipKind === "audio") {
            if (audioFadeInField && !audioFadeInField.activeFocus)
                audioFadeInField.value = root.clipData.fadeIn || 0
            if (audioFadeOutField && !audioFadeOutField.activeFocus)
                audioFadeOutField.value = root.clipData.fadeOut || 0
        }
    }

    Connections {
        target: EditorState
        function onSelectionChanged() { root.clipDataRevision++; root.refreshFields() }
        function onSelectedClipDataChanged() { root.clipDataRevision++; root.refreshFields() }
        function onTracksChanged() { root.clipDataRevision++; root.refreshFields() }
    }

    Component.onCompleted: refreshFields()

    Column {
        id: column
        width: root.width
        spacing: Theme.spacingXl

        EmptyState {
            visible: !root.supportsFade
            width: parent.width
            compact: true
            glyph: Theme.icons.sparkles
            title: qsTr("Not available")
            hint: qsTr("Animation applies to video, image, element, shape, text and audio clips.")
        }

        // ----- Audio: volume fades only ----------------------------------------------------
        Text {
            visible: root.clipKind === "audio"
            text: qsTr("Fade in / out (volume)")
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Row {
            visible: root.clipKind === "audio"
            width: parent.width
            spacing: 6

            ThemedNumberField {
                id: audioFadeInField
                to: Math.max(0.1, root.clipData.duration || 1)
                unit: "s"
                width: (parent.width - parent.spacing) / 2
                decimals: 2
                step: 0.05
                from: 0
                onEdited: v => EditorState.setClipFade(
                               EditorState.selectedTrack, EditorState.selectedClip,
                               v, root.clipData.fadeOut || 0)
            }
            ThemedNumberField {
                id: audioFadeOutField
                to: Math.max(0.1, root.clipData.duration || 1)
                unit: "s"
                width: (parent.width - parent.spacing) / 2
                decimals: 2
                step: 0.05
                from: 0
                onEdited: v => EditorState.setClipFade(
                               EditorState.selectedTrack, EditorState.selectedClip,
                               root.clipData.fadeIn || 0, v)
            }
        }

        Text {
            visible: root.clipKind === "audio"
            text: qsTr("Style")
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        CurveField {
            visible: root.clipKind === "audio"
            width: parent.width
            domain: "fade"
            curve: root.clipData.fadeCurve || "smooth"
            handles: root.clipData.fadeHandles || []
            onCurveChosen: (curve, handles) => {
                EditorState.setClipFadeCurve(EditorState.selectedTrack, EditorState.selectedClip,
                                             curve, handles)
                if (curve === "custom")
                    ShellBridge.main.openFadeCurve(EditorState.selectedTrack, EditorState.selectedClip)
            }
        }

        // ----- Visual: Filmora In / Out / Loop gallery --------------------------------------
        Row {
            visible: root.supportsBodyAnim
            spacing: Theme.spacingSm

            Repeater {
                model: [
                    { "id": "in", "label": qsTr("In") },
                    { "id": "out", "label": qsTr("Out") },
                    { "id": "loop", "label": qsTr("Loop") }
                ]
                delegate: ThemedToggleButton {
                    required property var modelData
                    width: 64
                    text: modelData.label
                    checked: root.slot === modelData.id
                    onClicked: {
                        root.slot = modelData.id
                        root.category = ""
                        root.refreshFields()
                    }
                }
            }
        }

        Text {
            visible: root.supportsBodyAnim
            width: parent.width
            wrapMode: Text.WordWrap
            text: root.slot === "loop"
                  ? qsTr("Plays over the whole clip, again and again, on top of In and Out.")
                  : (root.slot === "in" ? qsTr("How the clip enters. Hover a tile to see it.")
                                        : qsTr("How the clip leaves. Hover a tile to see it."))
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        ThemedTextField {
            id: searchField
            visible: root.supportsBodyAnim
            width: parent.width
            font.family: Theme.fontFamily
            placeholderText: qsTr("Search animations")
            text: root.searchQuery
            onTextChanged: root.searchQuery = text
            Accessible.name: qsTr("Search animations")
            rightPadding: text.length > 0 ? Theme.controlHeightSm + Theme.spacingSm : Theme.spacingLg
            Keys.onEscapePressed: text = ""

            IconButton {
                visible: searchField.text.length > 0
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.x
                variant: "ghost"
                buttonSize: Theme.controlHeightSm
                tooltip: qsTr("Clear search")
                onClicked: searchField.text = ""
            }
        }

        ScrollStrip {
            visible: root.supportsBodyAnim && root.searchNeedle.length === 0
            width: parent.width
            height: Theme.controlHeightSm

            Row {
                height: parent.height
                spacing: Theme.spacingSm

                ThemedChip {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("All")
                    variant: "secondary"
                    selected: root.category.length === 0
                    onClicked: root.category = ""
                }
                Repeater {
                    model: root.categories
                    delegate: ThemedChip {
                        required property var modelData
                        required property int index
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        variant: "secondary"
                        accentColor: Theme.categoryColor(index)
                        selected: root.category === modelData.id
                        onClicked: root.category = modelData.id
                    }
                }
            }
        }

        Grid {
            id: gallery
            visible: root.supportsBodyAnim
            width: parent.width
            readonly property real gap: Theme.spacingMd
            columns: Math.max(2, Math.floor((width + gap) / (78 + gap)))
            columnSpacing: gap
            rowSpacing: gap
            readonly property real tileWidth: Math.floor((width - gap * (columns - 1)) / columns)

            Repeater {
                model: root.tileModel
                delegate: ClipAnimTile {
                    required property var modelData
                    slot: root.slot
                    kind: modelData.id
                    label: modelData.label
                    tileWidth: gallery.tileWidth
                    selected: modelData.id.length === 0
                              ? (root.slotData.kind || "none") === "none"
                              : root.slotData.kind === modelData.id
                    playing: root.visible && !EditorState.playing && modelData.id.length > 0
                             && (Theme.touchUi ? selected : hovered)
                    onClicked: root.pick(modelData.id)
                }
            }
        }

        Text {
            visible: root.supportsBodyAnim && root.searchNeedle.length > 0 && root.tileModel.length === 0
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("No animations match “%1”.").arg(root.searchQuery.trim())
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Text {
            visible: root.supportsBodyAnim && root.slot === "in"
            text: qsTr("In: style and duration")
            SearchAnchor {
                searchId: "animation-in"
                title: qsTr("In animation")
                keywords: "intro enter fade slide pop zoom bounce flip spin swing elastic glitch string blur typewriter typing"
            }
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Row {
            visible: root.supportsBodyAnim && root.slot === "in"
            width: parent.width
            spacing: 6

            CurveField {
                width: Math.max(40, parent.width - parent.spacing - 72)
                anchors.verticalCenter: parent.verticalCenter
                domain: "fade"
                curve: root.animIn.curve || root.clipData.fadeCurve || "smooth"
                handles: root.animIn.handles || []
                onCurveChosen: (curve, handles) => root.setStyle("animIn", curve, handles)
            }
            ThemedNumberField {
                id: animInDurationField
                to: 10
                unit: "s"
                width: 72
                decimals: 2
                step: 0.05
                from: 0
                onEdited: v => root.setAnim("animIn", { duration: v })
            }
        }

        Text {
            visible: root.supportsBodyAnim && root.slot === "out"
            text: qsTr("Out: style and duration")
            SearchAnchor {
                searchId: "animation-out"
                title: qsTr("Out animation")
                keywords: "outro exit fade slide pop zoom flip spin"
            }
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Row {
            visible: root.supportsBodyAnim && root.slot === "out"
            width: parent.width
            spacing: 6

            CurveField {
                width: Math.max(40, parent.width - parent.spacing - 72)
                anchors.verticalCenter: parent.verticalCenter
                domain: "fade"
                curve: root.animOut.curve || root.clipData.fadeCurve || "smooth"
                handles: root.animOut.handles || []
                onCurveChosen: (curve, handles) => root.setStyle("animOut", curve, handles)
            }
            ThemedNumberField {
                id: animOutDurationField
                to: 10
                unit: "s"
                width: 72
                decimals: 2
                step: 0.05
                from: 0
                onEdited: v => root.setAnim("animOut", { duration: v })
            }
        }

        Text {
            visible: root.supportsBodyAnim && root.slot === "loop"
            text: qsTr("Loop: period and strength")
            SearchAnchor {
                searchId: "animation-loop"
                title: qsTr("Loop animation")
                keywords: "loop repeat float pulse heartbeat swing sway shake wobble blink"
            }
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Row {
            visible: root.supportsBodyAnim && root.slot === "loop"
            width: parent.width
            spacing: 6

            ThemedNumberField {
                id: loopPeriodField
                width: (parent.width - parent.spacing) / 2
                from: 0.1
                to: 10
                unit: "s"
                decimals: 2
                step: 0.05
                onEdited: v => root.setAnim("animLoop", { duration: v })
            }
            ThemedNumberField {
                id: loopStrengthField
                width: (parent.width - parent.spacing) / 2
                from: 0
                to: 300
                unit: "%"
                decimals: 0
                step: 5
                onEdited: v => root.setAnim("animLoop", { strength: v / 100 })
            }
        }

        SearchAnchor {
            searchId: "animation-custom-curve"
            title: qsTr("Custom curve")
            keywords: "easing"
            target: animationCustomCurveButton
        }
        ThemedButton {
            id: animationCustomCurveButton
            visible: root.supportsBodyAnim && root.slot !== "loop"
                     && ((root.animIn.curve || "") === "custom"
                         || (root.animOut.curve || "") === "custom"
                         || (root.clipData.fadeCurve || "") === "custom")
            width: parent.width
            text: qsTr("Edit custom curve…")
            variant: "secondary"
            onClicked: ShellBridge.main.openFadeCurve(
                           EditorState.selectedTrack, EditorState.selectedClip)
        }

        Text {
            visible: root.supportsBodyAnim && root.clipKind === "text"
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Letter and word animations live in the Text tab, under Animate. This moves the whole clip.")
            color: Theme.c.animationInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
}
