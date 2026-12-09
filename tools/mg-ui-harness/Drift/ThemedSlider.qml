import QtQuick
import QtQuick.Controls.Basic
Slider {
    id: s
    property bool showValueTooltip: true
    property var valueFormatter: function (v) { return Number(v).toFixed(2) }
    property string label: ""
    property bool lockWhilePlaying: false
    property real defaultValue: NaN
    property var detents: []
    property real detentRange: 0.015
    property bool escapeCancels: false
    property string tooltip: ""
    background: Rectangle { x: s.leftPadding; y: s.topPadding + s.availableHeight / 2 - 2; width: s.availableWidth; height: 4; radius: 2; color: Theme.sliderTrack
        Rectangle { width: s.visualPosition * parent.width; height: 4; radius: 2; color: Theme.accent } }
    handle: Rectangle { x: s.leftPadding + s.visualPosition * (s.availableWidth - 14); y: s.topPadding + s.availableHeight / 2 - 7; width: 14; height: 14; radius: 7; color: "white" }
}
