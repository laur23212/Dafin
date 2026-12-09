import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Shapes
import Drift

Window {
    id: win
    visible: true
    width: harnessShot === "media" ? 520 : harnessShot === "clip" ? 900 : 1440
    height: harnessShot === "media" ? 560 : harnessShot === "clip" ? 520 : 900
    color: Theme.appBackground

    // ---------- the workspace (approved layout, 1440 x 900) ----------
    ColumnLayout {
        visible: harnessShot.indexOf("workspace") === 0
        anchors.fill: parent
        spacing: 1
        MgTopBar { Layout.fillWidth: true; Layout.preferredHeight: implicitHeight }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 1
            MgLayersPanel { Layout.preferredWidth: 260; Layout.fillHeight: true }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0
                MgStageToolbar { Layout.fillWidth: true; Layout.preferredHeight: 40 }
                StandInPreview { Layout.fillWidth: true; Layout.fillHeight: true }
                // stand-in for PreviewPanel's own transport row, with the new quality pill
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    color: Theme.panelBackground
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        IconButton { glyph: "▶"; tooltip: "Play" }
                        ThemedLabel { tone: "default"; text: "00:00:02:10 / 00:00:06:00" }
                        Item { Layout.fillWidth: true }
                        ThemedChip { variant: "outline"; text: "Half · " + (EditorState.motionGraphics.previewBlur ? "blur on" : "blur off") }
                        ThemedButton { variant: "ghost"; text: "Fit" }
                    }
                }
            }
            MgInspector { Layout.preferredWidth: 340; Layout.fillHeight: true; tab: harnessShot === "workspace-camera" ? "camera" : "style" }
        }
        MgMiniTimeline { Layout.fillWidth: true; Layout.preferredHeight: 190; graph: harnessShot === "workspace-graph" }
    }

    // ---------- Media > Motion Graphics ----------
    Rectangle {
        visible: harnessShot === "media"
        anchors.fill: parent
        color: Theme.panelBackground
        Column {
            anchors.fill: parent
            Row {
                height: 40; leftPadding: 10; spacing: 6
                ThemedChip { text: "Project media"; anchors.verticalCenter: parent.verticalCenter }
                ThemedChip { text: "Motion Graphics"; selected: true; anchors.verticalCenter: parent.verticalCenter }
            }
            MotionGraphicsMediaSection { width: parent.width; height: parent.height - 40 }
        }
    }

    // ---------- a motion graphic clip on the main timeline: badge + reduced inspector ----------
    RowLayout {
        visible: harnessShot === "clip"
        anchors.fill: parent
        spacing: 1
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.panelBackground
            ThemedLabel { x: 12; y: 10; tone: "default"; text: "Main timeline (stand-in): the clip from Media, marked MG; double-click opens Motion Graphics" }
            Rectangle {
                x: 12 + 2 * 60; y: 60; width: 6 * 60; height: 46; radius: 4
                color: "#5b6ee1"; border.color: "white"; border.width: 2
                Rectangle { x: 4; y: 3; width: 22; height: 14; radius: 3; color: Theme.accent
                    Text { anchors.centerIn: parent; text: "MG"; color: "white"; font.pixelSize: 9; font.bold: true } }
                Text { x: 32; y: 3; text: "Intro title"; color: "white"; font.pixelSize: 11 }
            }
            Repeater { model: 10; delegate: Text { required property int index; x: 12 + index * 60; y: 40; text: index + "s"; color: Theme.mutedForeground; font.pixelSize: 10 } }
        }
        Rectangle {
            Layout.preferredWidth: 340
            Layout.fillHeight: true
            color: Theme.panelBackground
            Column {
                x: 12; y: 12; width: parent.width - 24; spacing: 8
                ThemedLabel { tone: "default"; font.bold: true; text: "Properties › Motion Graphic" }
                MgClipInspector { width: parent.width }
            }
        }
    }

    // A stand-in picture: the actors as flat boxes and text, through the camera's real zoom; the overlays
    // (safe frame, look-at cross, camera path, start/end frames) come from the real camera queries.
    component StandInPreview: Rectangle {
        id: pv
        color: Theme.previewLetterbox
        SceneContext { id: pctx }
        readonly property var docv: (void pctx.rev, EditorState.sceneDocument(0, 0).document || ({}))
        readonly property real k: Math.min(width / 1920, height / 1080) * 0.92
        readonly property real ox: (width - 1920 * k) / 2
        readonly property real oy: (height - 1080 * k) / 2
        readonly property real zoom: pctx.camera.zoom || 1
        readonly property var pal: docv.palette || ({})
        function col(v) { const a = typeof v === "string" ? pal[v] : v; return a ? Qt.rgba(a[0] / 255, a[1] / 255, a[2] / 255, a.length > 3 ? a[3] / 255 : 1) : "white" }
        function px(x) { return pv.ox + (960 + (x - 960) * pv.zoom) * pv.k }
        function py(y) { return pv.oy + (540 + (y - 540) * pv.zoom) * pv.k }
        Rectangle { x: pv.ox; y: pv.oy; width: 1920 * pv.k; height: 1080 * pv.k; color: "#0d1117"; clip: true
            Repeater {
                model: (pv.docv.actors || []).filter(a => a.type === "rect")
                delegate: Rectangle { required property var modelData
                    x: pv.px(modelData.box[0]) - pv.ox; y: pv.py(modelData.box[1]) - pv.oy
                    width: (modelData.box[2] - modelData.box[0]) * pv.k * pv.zoom; height: (modelData.box[3] - modelData.box[1]) * pv.k * pv.zoom
                    color: pv.col(modelData.color) }
            }
            Repeater {
                model: (pv.docv.actors || []).filter(a => a.type === "image")
                delegate: Image { required property var modelData
                    x: pv.px(modelData.box[0]) - pv.ox; y: pv.py(modelData.box[1]) - pv.oy
                    width: (modelData.box[2] - modelData.box[0]) * pv.k * pv.zoom; height: (modelData.box[3] - modelData.box[1]) * pv.k * pv.zoom
                    source: modelData.src; fillMode: Image.PreserveAspectCrop }
            }
            Repeater {
                model: (pv.docv.actors || []).filter(a => a.type === "text")
                delegate: Text { required property var modelData
                    x: pv.px(modelData.at.baseline[0]) - pv.ox; y: pv.py(modelData.at.baseline[1]) - pv.oy - font.pixelSize * 0.95
                    text: modelData.text; color: pv.col(modelData.color); font.family: "DejaVu Sans"
                    font.pixelSize: modelData.size * pv.k * pv.zoom; font.bold: modelData.font === "semi" }
            }
        }
        // safe frame
        Rectangle { x: pv.ox + 1920 * pv.k * 0.05; y: pv.oy + 1080 * pv.k * 0.05; width: 1920 * pv.k * 0.9; height: 1080 * pv.k * 0.9
            color: "transparent"; border.color: Qt.rgba(1, 1, 1, 0.35); border.width: 1 }
        // look-at cross
        Item { x: pv.ox + 960 * pv.k; y: pv.oy + 540 * pv.k
            Rectangle { x: -12; width: 24; height: 2; color: Theme.accent }
            Rectangle { y: -12; width: 2; height: 24; color: Theme.accent } }
        // start / end frames of the camera (real visibleRegion) and the path
        readonly property var r0: pctx.ask("visibleRegion", { t: 0 })
        readonly property var r1: pctx.ask("visibleRegion", { t: pctx.duration })
        function poly(r) { const p = (r && r.region) ? r.region : (Array.isArray(r) ? r : []); return p.map(q => Qt.point(pv.ox + q[0] * pv.k, pv.oy + q[1] * pv.k)).concat(p.length ? [Qt.point(pv.ox + p[0][0] * pv.k, pv.oy + p[0][1] * pv.k)] : []) }
        Shape {
            anchors.fill: parent
            ShapePath { strokeColor: Qt.rgba(1, 1, 1, 0.55); strokeWidth: 1.5; strokeStyle: ShapePath.DashLine; fillColor: "transparent"; PathPolyline { path: pv.poly(pv.r0) } }
            ShapePath { strokeColor: Theme.accent; strokeWidth: 1.5; strokeStyle: ShapePath.DashLine; fillColor: "transparent"; PathPolyline { path: pv.poly(pv.r1) } }
        }
        // dolly / roll handles (as K3's camera tool draws them)
        Rectangle { x: pv.ox + 960 * pv.k - 90; y: pv.oy + 540 * pv.k - 90; width: 180; height: 180; radius: 90; color: "transparent"; border.color: Qt.rgba(1, 1, 1, 0.5) }
        Rectangle { x: pv.ox + 960 * pv.k - 7; y: pv.oy + 540 * pv.k - 97; width: 14; height: 14; radius: 7; color: Theme.accent }
        Rectangle { x: pv.ox + 960 * pv.k - 11; y: pv.oy + 540 * pv.k + 80; width: 22; height: 22; radius: 11; color: Theme.panelBackground; border.color: Theme.accent
            Text { anchors.centerIn: parent; text: "🎥"; font.pixelSize: 10 } }
        Text { x: 8; y: parent.height - 18; text: "stand-in picture: flat boxes through the camera's real zoom; the app draws the title with Skia"; color: Theme.mutedForeground; font.pixelSize: 10 }
    }
}
