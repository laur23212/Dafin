pragma ComponentBehavior: Bound
import QtQuick
import Drift
// Dafin: building a 3D scene from the selected mesh model clip — its real size, its shadows, the
// objects it holds (a whole street in one clip) and merging other selected model clips into it.
// Shown inside the 3D transform inspector for mesh models.
Column {
    id: section

    // The selected clip's data, as the inspector holds it.
    property var clipData: ({})
    property int revision: 0

    readonly property var objects: {
        void revision
        void EditorState.tracksRevision
        return EditorState.model3dObjects(EditorState.selectedTrack, EditorState.selectedClip)
    }
    readonly property var mergeable: {
        void revision
        void EditorState.selectionRevision
        return EditorState.selectedModelClipIds(EditorState.selectedTrack, EditorState.selectedClip)
    }
    property int selectedObject: -1
    readonly property var object: selectedObject >= 0 && selectedObject < objects.length ? objects[selectedObject] : null
    property string message: ""

    spacing: Theme.spacingMd

    component Heading: Text {
        color: Theme.c.transform3dPanel.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.Medium
    }
    component Note: Text {
        width: section.width
        color: Theme.c.transform3dPanel.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        wrapMode: Text.WordWrap
    }

    function setObject(key, value) {
        if (!object)
            return
        const patch = {}
        patch[key] = value
        const r = EditorState.setModel3dObject(EditorState.selectedTrack, EditorState.selectedClip,
                                               object.index, patch)
        message = r.ok ? "" : r.error
    }

    // ---- Real size -------------------------------------------------------------------------
    Heading {
        text: qsTr("Real size")
        SearchAnchor {
            searchId: "scene3d-real-size"
            title: qsTr("3D model real size")
            keywords: "3d model scale metres meters true size units scene"
        }
    }
    Note {
        text: {
            const m = section.clipData.model3d || {}
            const r = m.realSize
            return r ? qsTr("The file is %1 × %2 × %3 m.").arg(Number(r[0]).toFixed(2)).arg(Number(r[1]).toFixed(2)).arg(Number(r[2]).toFixed(2))
                     : qsTr("This file's size is not known yet.")
        }
    }
    Row {
        width: parent.width
        spacing: Theme.spacingXs
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("px per metre")
            color: Theme.c.transform3dPanel.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
        ThemedNumberField {
            id: pxPerMetre
            width: 90
            from: 1
            to: 10000
            decimals: 0
            unit: "px"
            value: EditorState.modelPxPerMetre()
            onEdited: v => EditorState.setModelPxPerMetre(v)
        }
    }
    Row {
        spacing: Theme.spacingXs
        ThemedButton {
            text: qsTr("Real size")
            variant: "secondary"
            tooltip: qsTr("Size this model to the file's true size, so a car and a person match. Keeps its centre. One undo step.")
            onClicked: {
                const r = EditorState.setModelRealSize(EditorState.selectedTrack, EditorState.selectedClip, pxPerMetre.value)
                section.message = r.ok ? "" : r.error
            }
        }
        ThemedButton {
            text: qsTr("All models")
            variant: "secondary"
            tooltip: qsTr("Real size for every 3D model on this timeline. One undo step.")
            onClicked: {
                const n = EditorState.setAllModelsRealSize(pxPerMetre.value)
                section.message = n > 0 ? qsTr("%n model(s) resized.", "", n) : qsTr("No model could be resized.")
            }
        }
    }
    ThemedSwitch {
        text: qsTr("Place new models at real size")
        tooltip: qsTr("New 3D models start at their true size instead of half the frame height.")
        checked: EditorState.newModelsAtRealSize()
        onToggled: EditorState.setNewModelsAtRealSize(checked)
    }

    // ---- Shadows ---------------------------------------------------------------------------
    Heading {
        text: qsTr("Sun shadows")
        SearchAnchor {
            searchId: "scene3d-shadows"
            title: qsTr("Cast and receive shadows")
            keywords: "3d sun shadow cast receive model"
        }
    }
    Note {
        text: qsTr("Shadows show once the sun is on (View & Lights panel).")
    }
    Row {
        spacing: Theme.spacingMd
        ThemedSwitch {
            id: castSwitch
            text: qsTr("Casts")
            Binding on checked { value: section.clipData.castShadow !== false }
            onToggled: EditorState.setClipShadows(EditorState.selectedTrack, EditorState.selectedClip,
                                                  checked, receiveSwitch.checked)
        }
        ThemedSwitch {
            id: receiveSwitch
            text: qsTr("Receives")
            Binding on checked { value: section.clipData.receiveShadow !== false }
            onToggled: EditorState.setClipShadows(EditorState.selectedTrack, EditorState.selectedClip,
                                                  castSwitch.checked, checked)
        }
    }

    // ---- Objects ---------------------------------------------------------------------------
    Heading {
        text: qsTr("Scene objects")
        SearchAnchor {
            searchId: "scene3d-objects"
            title: qsTr("3D scene objects")
            keywords: "3d scene outline objects many models one clip street city cars people merge"
        }
    }
    Note {
        text: qsTr("More models inside this clip, each placed in px from the clip's centre and standing on its base. They move, turn and scale with the clip.")
    }
    Repeater {
        model: section.objects
        delegate: Row {
            id: objectRow
            required property var modelData
            required property int index
            width: section.width
            spacing: Theme.spacingXs
            ThemedChip {
                width: objectRow.width - eye.width - remove.width - objectRow.spacing * 2
                text: objectRow.modelData.name
                selected: section.selectedObject === objectRow.index
                onClicked: section.selectedObject = section.selectedObject === objectRow.index ? -1 : objectRow.index
            }
            IconButton {
                id: eye
                buttonSize: 24
                iconSize: 14
                glyph: objectRow.modelData.hidden ? Theme.icons.eyeOff : Theme.icons.eye
                tooltip: objectRow.modelData.hidden ? qsTr("Show") : qsTr("Hide")
                onClicked: EditorState.setModel3dObject(EditorState.selectedTrack, EditorState.selectedClip,
                                                        objectRow.index, { "hidden": !objectRow.modelData.hidden })
            }
            IconButton {
                id: remove
                buttonSize: 24
                iconSize: 14
                glyph: Theme.icons.trash
                tooltip: qsTr("Remove from the scene")
                onClicked: {
                    if (section.selectedObject === objectRow.index)
                        section.selectedObject = -1
                    EditorState.removeModel3dObject(EditorState.selectedTrack, EditorState.selectedClip, objectRow.index)
                }
            }
        }
    }
    Grid {
        visible: !!section.object
        width: parent.width
        columns: 3
        columnSpacing: Theme.spacingXs
        rowSpacing: Theme.spacingXs
        Repeater {
            model: [
                { key: "x", label: "X", unit: "px", from: -1e6, to: 1e6, decimals: 0 },
                { key: "y", label: "Y", unit: "px", from: -1e6, to: 1e6, decimals: 0 },
                { key: "z", label: "Z", unit: "px", from: -1e6, to: 1e6, decimals: 0 },
                { key: "rotationX", label: qsTr("Tilt"), unit: "°", from: -360, to: 360, decimals: 1 },
                { key: "rotationY", label: qsTr("Turn"), unit: "°", from: -360, to: 360, decimals: 1 },
                { key: "rotationZ", label: qsTr("Roll"), unit: "°", from: -360, to: 360, decimals: 1 },
                { key: "scale", label: qsTr("Scale"), unit: "×", from: 0.01, to: 100, decimals: 2 }
            ]
            delegate: Column {
                id: cell
                required property var modelData
                width: (section.width - Theme.spacingXs * 2) / 3
                spacing: 2
                Text {
                    text: cell.modelData.label
                    color: Theme.c.transform3dPanel.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ThemedNumberField {
                    id: field
                    width: parent.width
                    from: cell.modelData.from
                    to: cell.modelData.to
                    decimals: cell.modelData.decimals
                    unit: cell.modelData.unit
                    Binding on value {
                        when: !field.activeFocus && !!section.object
                        value: section.object ? Number(section.object[cell.modelData.key]) : 0
                    }
                    onEdited: v => section.setObject(cell.modelData.key, v)
                }
            }
        }
    }
    Row {
        spacing: Theme.spacingXs
        ThemedButton {
            text: qsTr("Add model…")
            variant: "secondary"
            tooltip: qsTr("Add a .glb, .gltf or Sketchfab zip to this scene at its real size")
            onClicked: {
                const url = FileDialogs.openFile(qsTr("Add a model to the scene"),
                                                 [qsTr("3D models (*.glb *.gltf *.zip)")])
                if (!url || url.toString() === "")
                    return
                const r = EditorState.addModel3dObject(EditorState.selectedTrack, EditorState.selectedClip, url.toString(), {})
                section.message = r.ok ? "" : r.error
                if (r.ok)
                    section.selectedObject = r.index
            }
        }
        ThemedButton {
            visible: section.mergeable.length > 0
            text: qsTr("Merge %n selected", "", section.mergeable.length)
            variant: "secondary"
            tooltip: qsTr("Move the other selected 3D models into this clip as objects, where they stand at the playhead. Their keyframes, effects and masks are not carried. One undo step.")
            onClicked: {
                const r = EditorState.mergeModelClipsIntoScene(EditorState.selectedTrack, EditorState.selectedClip, section.mergeable)
                section.message = r.ok ? ((r.warnings || []).join(" ")) : r.error
            }
        }
    }
    Note {
        visible: section.message.length > 0
        text: section.message
        color: Theme.c.transform3dPanel.foreground
    }
}
