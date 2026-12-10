import QtQuick
import Drift

// One editor layout on the Layout page of Settings: a small picture of how the panels sit, its
// name, the editor it follows and a line on what it is for. Click (or Enter / Space) picks it.
Rectangle {
    id: root

    // {id, name, description, like, windows, thumb} from Workspaces.layoutsFor().
    required property var layout
    property bool current: false
    signal picked()

    readonly property real pictureHeight: 86
    readonly property var thumb: root.layout.thumb ?? []

    implicitWidth: 196
    implicitHeight: content.implicitHeight + Theme.spacingLg * 2
    radius: Theme.radiusMd
    color: area.containsMouse ? Theme.popoverHover : Theme.raisedBackground
    border.width: root.current || root.activeFocus ? 2 : 1
    border.color: root.current ? Theme.accent : (root.activeFocus ? Theme.focusRing : Theme.border)

    activeFocusOnTab: true
    Accessible.role: Accessible.RadioButton
    Accessible.name: root.layout.name
    Accessible.description: root.layout.description
    Accessible.checked: root.current
    Keys.onReturnPressed: root.picked()
    Keys.onEnterPressed: root.picked()
    Keys.onSpacePressed: root.picked()

    function _label(type, tabs) {
        const named = type === "preview" ? qsTr("Preview")
                    : type === "timeline" ? qsTr("Timeline")
                    : type === "assets" ? (tabs > 1 ? qsTr("Library + Properties") : qsTr("Library"))
                    : type === "properties" ? qsTr("Properties")
                    : type === "sourceViewer" ? qsTr("Source")
                    : ""
        return named
    }
    function _tint(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a)
    }
    function _fill(type) {
        switch (type) {
        case "preview": return root._tint(Theme.accent, 0.55)
        case "timeline": return root._tint(Theme.mutedForeground, 0.45)
        case "assets": return root._tint(Theme.foreground, 0.28)
        case "properties": return root._tint(Theme.foreground, 0.16)
        default: return root._tint(Theme.foreground, 0.2)
        }
    }

    Column {
        id: content
        anchors.fill: parent
        anchors.margins: Theme.spacingLg
        spacing: Theme.spacingSm

        Rectangle {
            id: picture
            width: parent.width
            height: root.pictureHeight
            radius: Theme.radiusSm
            color: Theme.panelBackground
            clip: true

            Repeater {
                model: root.thumb

                Rectangle {
                    id: block
                    required property var modelData
                    x: modelData.x * picture.width + 1.5
                    y: modelData.y * picture.height + 1.5
                    width: Math.max(2, modelData.w * picture.width - 3)
                    height: Math.max(2, modelData.h * picture.height - 3)
                    radius: 2
                    color: root._fill(modelData.type)

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 4
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        visible: parent.width > 40 && parent.height > 14
                        text: root._label(block.modelData.type, block.modelData.tabs)
                        color: Theme.foreground
                        opacity: 0.8
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                    }
                }
            }

            // A layout with a second window (Dual) says so, because the picture shows only the main one.
            Rectangle {
                visible: (root.layout.windows ?? 1) > 1
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: Theme.spacingXs
                width: windowsText.implicitWidth + Theme.spacingMd * 2
                height: windowsText.implicitHeight + 4
                radius: height / 2
                color: Theme.accent

                Text {
                    id: windowsText
                    anchors.centerIn: parent
                    text: qsTr("+ Preview window")
                    color: Theme.accentForeground
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                }
            }
        }

        Row {
            width: parent.width
            spacing: Theme.spacingSm

            Text {
                width: parent.width - (root.current ? checkMark.width + Theme.spacingSm : 0)
                text: root.layout.name
                elide: Text.ElideRight
                color: Theme.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.Medium
            }

            IconGlyph {
                id: checkMark
                visible: root.current
                glyph: Theme.icons.check
                iconSize: Theme.iconSizeSm
                iconColor: Theme.accent
            }
        }

        Text {
            width: parent.width
            visible: text.length > 0
            text: root.layout.like ?? ""
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Theme.accent
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Text {
            width: parent.width
            text: root.layout.description ?? ""
            wrapMode: Text.WordWrap
            maximumLineCount: 4
            elide: Text.ElideRight
            color: Theme.mutedForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            root.forceActiveFocus()
            root.picked()
        }
    }
}
