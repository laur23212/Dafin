import QtQuick

// What the Video Scopes show, shared by the strip under the preview and the floating window so
// switching between them keeps the choices.
QtObject {
    id: root

    // "row": four across; "grid": two by two; "two": two across; "one": a single wide scope.
    property string layout: "row"
    // One entry per scope: {kind, channels, skin}. Only the first `count` are drawn.
    property var slots: [
        { kind: "parade", channels: "rgb", skin: true },
        { kind: "waveform", channels: "y", skin: true },
        { kind: "vectorscope", channels: "rgb", skin: true },
        { kind: "histogram", channels: "rgb", skin: true }
    ]
    readonly property int count: layout === "one" ? 1 : layout === "two" ? 2 : 4
    readonly property int columns: layout === "one" ? 1 : layout === "row" ? 4 : 2

    function setSlot(index, patch) {
        const next = root.slots.slice()
        next[index] = Object.assign({}, next[index], patch)
        root.slots = next
    }
}
