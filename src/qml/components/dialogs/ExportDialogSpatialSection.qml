import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: keeps a 360°, 180° or VR video a 360°, 180° or VR video after export. Dafin exports the
// frames as they are (an equirectangular picture, the two eyes stacked or side by side); this
// writes the tags that tell YouTube, video players and headsets how to show them: the spherical
// video tags (sv3d / st3d in MP4, Projection / StereoMode in MKV and WebM). Without them the file
// plays as a flat, stretched picture.
Column {
    id: section
    required property var dialog

    width: parent.width
    spacing: Theme.spacingSm
    visible: dialog.exportTab === "local" && dialog.isVideoExport
    height: visible ? implicitHeight : 0
    clip: true

    ThemedSwitch {
        id: spatialSwitch
        text: qsTr("360° / 180° / VR video")
        enabled: section.dialog.formatKeepsSpatial
        checked: section.dialog.spatialOn && section.dialog.formatKeepsSpatial
        tooltip: qsTr("Tag the file as a 360°, 180° or VR video so players and sites show it as one")
        onToggled: {
            if (checked) {
                if (section.dialog.projection === "flat")
                    section.dialog.projection = "360"
            } else {
                section.dialog.projection = "flat"
                section.dialog.stereoMode = "mono"
            }
            // A click breaks the binding; put it back so a format change shows up here.
            checked = Qt.binding(function () {
                return section.dialog.spatialOn && section.dialog.formatKeepsSpatial
            })
        }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        visible: !section.dialog.formatKeepsSpatial
        height: visible ? implicitHeight : 0
        wrapMode: Text.WordWrap
        text: qsTr("360° and VR tags are written in MP4, MKV and WebM. Pick one of those to keep a 360° or VR video one after export.")
    }

    GridLayout {
        width: parent.width
        visible: section.dialog.spatialOn && section.dialog.formatKeepsSpatial
        columns: 2
        columnSpacing: Theme.spacingXl
        rowSpacing: Theme.spacingSm

        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            size: "sm"
            text: qsTr("View")
        }
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            size: "sm"
            text: qsTr("Eyes")
        }

        ThemedComboBox {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "360", label: qsTr("360° (all around, 2:1 picture)") },
                { id: "180", label: qsTr("180° (front half, VR180)") },
                { id: "flat", label: qsTr("Flat (VR 3D only)") }
            ]
            currentIndex: Math.max(0, indexOfValue(section.dialog.projection))
            onActivated: function (index) {
                section.dialog.projection = currentValue
                if (currentValue === "flat" && section.dialog.stereoMode === "mono")
                    section.dialog.stereoMode = "top-bottom"
            }
        }

        ThemedComboBox {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "mono", label: qsTr("Mono (one picture)") },
                { id: "top-bottom", label: qsTr("VR 3D · top/bottom (left eye on top)") },
                { id: "side-by-side", label: qsTr("VR 3D · side by side (left eye left)") }
            ]
            currentIndex: Math.max(0, indexOfValue(section.dialog.stereoMode))
            onActivated: function (index) { section.dialog.stereoMode = currentValue }
        }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        visible: section.dialog.spatialOn && section.dialog.formatKeepsSpatial
        height: visible ? implicitHeight : 0
        wrapMode: Text.WordWrap
        color: section.shapeWarning.length ? Theme.c.toast.warning : Theme.c.themedComboBox.foreground
        opacity: section.shapeWarning.length ? 1 : 0.7
        text: section.shapeWarning.length
              ? section.shapeWarning
              : qsTr("The picture is exported as it is; the file is tagged so YouTube, players and headsets show it as %1.")
                    .arg(section.dialog.projection === "180" ? qsTr("a 180° view") : section.dialog.projection === "360" ? qsTr("a 360° sphere") : qsTr("3D"))
    }

    // An equirectangular picture has a fixed shape: 2:1 for 360° mono, 1:1 for 360° top/bottom,
    // 1:1 per eye for 180° (2:1 side by side). A project of another shape is probably not one.
    readonly property string shapeWarning: {
        var sz = section.dialog.exportSize
        if (!(sz.width > 0) || !(sz.height > 0) || section.dialog.projection === "flat")
            return ""
        var want = 0
        var p = section.dialog.projection
        var st = section.dialog.stereoMode
        if (p === "360")
            want = st === "top-bottom" ? 1 : st === "side-by-side" ? 4 : 2
        else
            want = st === "top-bottom" ? 0.5 : st === "side-by-side" ? 2 : 1
        var have = sz.width / sz.height
        if (Math.abs(have - want) / want <= 0.03)
            return ""
        return qsTr("This project is %1×%2; a %3 picture is usually %4:1. Check the project size (Project settings) so the sphere is not stretched.")
               .arg(sz.width).arg(sz.height)
               .arg(p === "180" ? qsTr("180°") : qsTr("360°"))
               .arg(Math.round(want * 100) / 100)
    }
}
