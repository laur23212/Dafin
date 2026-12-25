import QtQuick
import Drift

// The Color panel's Warper tab beside the same warper as a Video Scope, with one colour moved.
Item {
    id: root
    implicitWidth: 1440
    implicitHeight: 760

    property bool placed: false
    readonly property bool previewReady: placed

    PreviewMockData {
        id: mock
        onReadyChanged: settle.start()
    }
    Timer {
        id: settle
        interval: 400
        onTriggered: {
            EditorState.color.setText("warp", "cw1|hsp|12x6|3,4,-0.35,0.05,0;3,3,-0.3,0.04,0|2,3;2,4|6x6@240||")
            after.start()
        }
    }
    // The clouds follow the preview's next frame.
    Timer {
        id: after
        interval: 1500
        onTriggered: root.placed = true
    }

    ColorPanel {
        id: panel
        width: 720
        height: parent.height
        shown: true
        tab: 5
    }
    VideoScopesView {
        anchors.left: panel.right
        anchors.right: parent.right
        height: 380
        active: true
        scopeState: VideoScopesState {
            layout: "two"
            slots: [
                { kind: "warper", channels: "rgb", skin: true },
                { kind: "vectorscope", channels: "rgb", skin: true },
                { kind: "parade", channels: "rgb", skin: true },
                { kind: "histogram", channels: "rgb", skin: true }
            ]
        }
    }
    PreviewPanel {
        anchors.left: panel.right
        anchors.right: parent.right
        y: 380
        height: parent.height - y
    }
}
