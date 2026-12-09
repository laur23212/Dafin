import QtQuick
Item {
    required property string kind
    required property var payload
    property string label: ""
    property string thumbnail: ""
    property string glyph: ""
    property bool hasContextMenu: false
    readonly property bool hovered: hh.hovered
    readonly property bool active: false
    signal tapped()
    signal doubleTapped()
    signal contextMenuRequested()
    HoverHandler { id: hh }
}
