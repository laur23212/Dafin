import QtQuick
import Drift

// Dafin: the Color Warper's picture: the colour ground, the frame's own colours as a cloud, and the
// grid to drag. Shared by the Color panel's Warper tab and the Video Scopes.
Item {
    id: root

    // The grade's "warp" text.
    property string text: ""
    property alias tone: plot.tone
    property alias lock: plot.lock
    readonly property alias plot: plot
    // True while on screen: only then are the preview's frames looked at.
    property bool shown: false
    property bool names: width >= 220

    signal began()
    signal changed(string text)
    signal ended()

    readonly property var scopes: EditorState.color.scopes
    // A hue's place on the web: red upper left, blue right, as on a vectorscope.
    readonly property var hueNames: [
        { hue: 0, label: qsTr("red") }, { hue: 60, label: qsTr("yellow") }, { hue: 120, label: qsTr("green") },
        { hue: 180, label: qsTr("cyan") }, { hue: 240, label: qsTr("blue") }, { hue: 300, label: qsTr("magenta") }
    ]
    function axisNames(axis) {
        const near = [
            { hue: 240, left: qsTr("yellows"), right: qsTr("blues") },
            { hue: 180, left: qsTr("reds"), right: qsTr("cyans") },
            { hue: 210, left: qsTr("oranges"), right: qsTr("sky blues") },
            { hue: 300, left: qsTr("greens"), right: qsTr("magentas") }
        ].find(a => Math.abs(a.hue - axis) < 1)
        return near ?? { left: "", right: "" }
    }

    property bool held: false
    function syncHeld() {
        if (root.shown && !root.held) {
            root.scopes.acquireWarp()
            root.held = true
        } else if (!root.shown && root.held) {
            root.scopes.releaseWarp()
            root.held = false
        }
    }
    onShownChanged: syncHeld()
    Component.onCompleted: syncHeld()
    Component.onDestruction: {
        if (root.held)
            root.scopes.releaseWarp()
    }
    onTextChanged: if (root.shown) root.scopes.setWarpText(root.text)
    onHeldChanged: if (root.held) root.scopes.setWarpText(root.text)

    ColorWarpGround {
        anchors.fill: parent
        tone: plot.tone
        axis: plot.axis
    }

    Image {
        anchors.fill: plot
        source: root.held ? (plot.tone ? "image://color/scope/warp-tone?s=" : "image://color/scope/warp-web?s=")
                            + root.scopes.serial : ""
        cache: false
        fillMode: plot.tone ? Image.Stretch : Image.PreserveAspectFit
        smooth: true
    }

    Repeater {
        model: root.names && !plot.tone ? root.hueNames : []
        delegate: Text {
            required property var modelData
            readonly property real angle: (modelData.hue + 120) * Math.PI / 180
            // Just outside the outer ring; yellow and blue, at the edges, sit above their spoke.
            readonly property real reach: Math.min(root.width, root.height) / 2 * 0.92 + height * 0.9
            readonly property bool atEdge: Math.abs(Math.sin(angle)) < 0.1
            x: Math.max(3, Math.min(root.width - width - 3, root.width / 2 + Math.cos(angle) * reach - width / 2))
            y: root.height / 2 - Math.sin(angle) * reach - height / 2 - (atEdge ? height * 1.6 : 0)
            text: modelData.label
            color: Theme.c.scopes.label
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
    Text {
        visible: root.names && plot.tone
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spacingSm
        text: root.axisNames(plot.axis).left
        color: Theme.c.scopes.label
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
    Text {
        visible: root.names && plot.tone
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spacingSm
        text: root.axisNames(plot.axis).right
        color: Theme.c.scopes.label
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
    Text {
        visible: root.names && plot.tone
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Theme.spacingSm
        text: qsTr("bright ↑")
        color: Theme.c.scopes.label
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    ColorWarpPlot {
        id: plot
        anchors.fill: parent
        // The tone grid has points on its very edge; the web has its own margin.
        anchors.margins: tone ? 7 : 0
        text: root.text
        handleRadius: Theme.touchInput ? 6 : 4
        onBegan: root.began()
        onChanged: text => root.changed(text)
        onEnded: root.ended()
        Accessible.role: Accessible.Canvas
        Accessible.name: qsTr("Color Warper")
    }
}
