pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift
// How the 3D viewport looks and behaves (grid, snapping, lens, navigation), and the lights of the
// selected model. These are editor preferences, kept across projects.
PanelFrame {
    id: root
    SearchAnchor {
        searchId: "view3d-panel"
        title: qsTr("View & Lights")
        keywords: "3d viewport grid snap navigation lights"
    }

    property bool shown: false

    readonly property var clipData: {
        void EditorState.selectionRevision
        void EditorState.tracksRevision
        return EditorState.selectedClipData
    }
    readonly property bool hasLightable: !!clipData && clipData.kind === "model3d"
                                         && !!clipData.model3d && !clipData.model3d.isSplat

    component Heading: Text {
        color: Theme.c.view3dPanel.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.Medium
    }

    AssetsPanelHeader {
        id: header
        width: parent.width
        height: Theme.panelHeaderHeight
        title: qsTr("View & Lights")
    }

    Flickable {
        id: flick
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        clip: true
        contentWidth: width
        contentHeight: content.implicitHeight + Theme.spacingLg * 2
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar {}

        Column {
            id: content
            x: Theme.spacingLg
            y: Theme.spacingLg
            width: flick.width - Theme.spacingLg * 2
            spacing: Theme.spacingMd

            Heading {
                text: qsTr("Grid")
                SearchAnchor {
                    searchId: "view3d-grid"
                    title: qsTr("3D grid")
                    keywords: "floor ground plane show hide size spacing"
                }
            }
            ThemedSwitch {
                text: qsTr("Show grid")
                tooltip: qsTr("The floor grid drawn under the scene in the 3D viewport")
                Binding on checked { value: EditorState.preview.showGrid }
                onToggled: EditorState.preview.showGrid = checked
            }
            Column {
                width: parent.width
                spacing: 4
                enabled: EditorState.preview.showGrid
                Text {
                    text: qsTr("Grid size")
                    color: Theme.c.view3dPanel.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ThemedNumberField {
                    id: gridField
                    width: parent.width
                    from: 0
                    to: 100000
                    step: 10
                    unit: "px"
                    Binding on value { when: !gridField.activeFocus; value: EditorState.preview.gridSize }
                    onEdited: v => EditorState.preview.gridSize = v
                }
                Text {
                    width: parent.width
                    text: qsTr("Spacing between lines. 0 picks one from the canvas size.")
                    color: Theme.c.view3dPanel.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    wrapMode: Text.WordWrap
                }
            }

            Heading {
                text: qsTr("Snapping")
                SearchAnchor {
                    searchId: "view3d-snap"
                    title: qsTr("3D snapping")
                    keywords: "snap step translate rotate rotation increment"
                }
            }
            Row {
                width: parent.width
                spacing: Theme.spacingMd

                Column {
                    width: (parent.width - parent.spacing) / 2
                    spacing: 4
                    Text {
                        text: qsTr("Move step")
                        color: Theme.c.view3dPanel.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                    }
                    ThemedNumberField {
                        id: moveSnapField
                        width: parent.width
                        from: 0
                        to: 10000
                        step: 10
                        unit: "px"
                        Binding on value { when: !moveSnapField.activeFocus; value: EditorState.preview.translateSnap }
                        onEdited: v => EditorState.preview.translateSnap = v
                    }
                }
                Column {
                    width: (parent.width - parent.spacing) / 2
                    spacing: 4
                    Text {
                        text: qsTr("Rotation step")
                        color: Theme.c.view3dPanel.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                    }
                    ThemedNumberField {
                        id: rotateSnapField
                        width: parent.width
                        from: 0
                        to: 180
                        step: 5
                        decimals: 1
                        unit: "°"
                        Binding on value { when: !rotateSnapField.activeFocus; value: EditorState.preview.rotationSnap }
                        onEdited: v => EditorState.preview.rotationSnap = v
                    }
                }
            }
            Text {
                width: parent.width
                text: qsTr("Gizmo drags move and turn in these steps; hold Ctrl for free movement. 0 turns a step off.")
                color: Theme.c.view3dPanel.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                wrapMode: Text.WordWrap
            }

            Heading {
                text: qsTr("Navigation")
                SearchAnchor {
                    searchId: "view3d-navigation"
                    title: qsTr("3D navigation")
                    keywords: "blender maya orbit pan dolly field of view fov orthographic lens"
                }
            }
            Column {
                width: parent.width
                spacing: 4
                Text {
                    text: qsTr("Editor field of view")
                    color: Theme.c.view3dPanel.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ThemedSlider {
                    id: fovSlider
                    width: parent.width
                    label: qsTr("Editor field of view")
                    from: 10
                    to: 120
                    stepSize: 1
                    valueFormatter: function (v) { return Math.round(v) + "°" }
                    Binding on value { when: !fovSlider.pressed; value: EditorState.preview.editorFov }
                    onMoved: EditorState.preview.editorFov = value
                }
            }
            Column {
                width: parent.width
                spacing: 4
                Text {
                    text: qsTr("Navigation scheme")
                    color: Theme.c.view3dPanel.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ThemedComboBox {
                    readonly property var ids: ["game", "blender", "maya"]
                    width: parent.width
                    model: [qsTr("Game"), qsTr("Blender"), qsTr("Maya")]
                    currentIndex: Math.max(0, ids.indexOf(EditorState.preview.navigationScheme))
                    tooltip: qsTr("Game: left-drag on empty space orbits, right-drag pans, Q/E turn the view, as in a decorating game. Blender: middle-drag orbits, Shift pans, Ctrl dollies. Maya: Alt with the left, middle or right button orbits, pans or dollies.")
                    onActivated: EditorState.preview.navigationScheme = ids[currentIndex]
                }
            }
            ThemedSwitch {
                text: qsTr("Orbit around selection")
                tooltip: qsTr("Orbit about the selected clip's centre instead of the view's target")
                Binding on checked { value: EditorState.preview.orbitAroundSelection }
                onToggled: EditorState.preview.orbitAroundSelection = checked
            }
            ThemedSwitch {
                text: qsTr("Orthographic")
                tooltip: qsTr("Draw the viewport without perspective (Numpad 5)")
                Binding on checked { value: EditorState.preview.orthographic }
                onToggled: EditorState.preview.orthographic = checked
            }

            // Dafin: the project's sun. It only darkens: models cast shadows on each other and on
            // a shadow-catcher floor, drawn over whatever is behind the models (a photo, a sky).
            Heading {
                text: qsTr("Sun & shadows")
                SearchAnchor {
                    searchId: "view3d-sun"
                    title: qsTr("Sun and shadows")
                    keywords: "3d sun shadow light direction ground floor catcher azimuth elevation"
                }
            }
            Column {
                id: sun
                width: parent.width
                spacing: Theme.spacingSm
                property int revision: 0
                readonly property var state: {
                    void revision
                    void EditorState.tracksRevision
                    return EditorState.sunState()
                }
                function set(key, value) {
                    const patch = {}
                    patch[key] = value
                    EditorState.setSun(patch)
                }
                Connections {
                    target: EditorState
                    function onSunChanged() { sun.revision++ }
                }

                ThemedSwitch {
                    text: qsTr("Sun")
                    tooltip: qsTr("Light the 3D models from one direction and let them cast shadows. Project setting; one undo step.")
                    Binding on checked { value: !!sun.state.enabled }
                    onToggled: sun.set("enabled", checked)
                }
                Repeater {
                    model: [
                        { key: "azimuth", label: qsTr("Direction"), from: 0, to: 360, step: 1, fmt: v => Math.round(v) + "°",
                          tip: qsTr("Where the sun is around the scene: 0° in front (behind the viewer), 90° right, 180° behind the scene.") },
                        { key: "elevation", label: qsTr("Height"), from: 1, to: 90, step: 1, fmt: v => Math.round(v) + "°",
                          tip: qsTr("How high the sun is: low makes long shadows, 90° is straight overhead.") },
                        { key: "strength", label: qsTr("Darkness"), from: 0, to: 1, step: 0.01, fmt: v => Math.round(v * 100) + "%",
                          tip: qsTr("How dark the shadows are.") },
                        { key: "softness", label: qsTr("Softness"), from: 0, to: 1, step: 0.01, fmt: v => Math.round(v * 100) + "%",
                          tip: qsTr("How blurred the shadows' edges are.") }
                    ]
                    delegate: ThemedSlider {
                        id: sunSlider
                        required property var modelData
                        width: sun.width
                        enabled: !!sun.state.enabled
                        label: modelData.label
                        from: modelData.from
                        to: modelData.to
                        stepSize: modelData.step
                        valueFormatter: modelData.fmt
                        Binding on value { when: !sunSlider.pressed; value: Number(sun.state[sunSlider.modelData.key]) }
                        // One undo step per drag, not one per pixel.
                        onPressedChanged: if (!pressed) sun.set(modelData.key, value)
                        onMoved: if (!pressed) sun.set(modelData.key, value)
                    }
                }
                Text {
                    text: qsTr("Shadow floor")
                    color: Theme.c.view3dPanel.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ThemedComboBox {
                    readonly property var ids: ["off", "auto", "fixed"]
                    width: parent.width
                    enabled: !!sun.state.enabled
                    model: [qsTr("None"), qsTr("Under the lowest model"), qsTr("At a height")]
                    currentIndex: Math.max(0, ids.indexOf(sun.state.ground || "off"))
                    tooltip: qsTr("An invisible floor that only shows the shadows falling on it, over the picture behind the models.")
                    onActivated: sun.set("ground", ids[currentIndex])
                }
                Row {
                    visible: sun.state.ground === "fixed"
                    spacing: Theme.spacingXs
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Floor Y")
                        color: Theme.c.view3dPanel.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                    }
                    ThemedNumberField {
                        id: groundField
                        width: 100
                        decimals: 0
                        unit: "px"
                        Binding on value { when: !groundField.activeFocus; value: Number(sun.state.groundY) || 0 }
                        onEdited: v => sun.set("groundY", v)
                    }
                }
            }

            Heading {
                text: qsTr("Lights")
                SearchAnchor {
                    searchId: "view3d-lights"
                    title: qsTr("3D model lights")
                    keywords: "light ambient spot brightness shading"
                }
            }
            Text {
                width: parent.width
                visible: !root.hasLightable
                text: qsTr("Select a 3D model to edit its lights.")
                color: Theme.c.view3dPanel.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                wrapMode: Text.WordWrap
            }
            Model3DLighting {
                width: parent.width
                visible: root.hasLightable
            }
        }
    }
}
