import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the colour every shape in the Shapes tab is shown and added in. Until one is picked
// (and again after "Original colours") each shape keeps its own; the choice lasts for the session.
Rectangle {
    id: root

    readonly property string picked: EditorState.libraryShapeColor

    width: content.width + Theme.spacingSm * 2
    height: Theme.controlHeightSm
    radius: height / 2
    color: "transparent"
    border.width: Theme.c.colorSwatchButton.borderWidth
    border.color: mouse.containsMouse || popup.visible ? Theme.c.colorSwatchButton.borderHover
                                                       : Theme.c.colorSwatchButton.border
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Shape colour")
    Accessible.onPressAction: popup.open()

    Row {
        id: content
        anchors.centerIn: parent
        spacing: Theme.spacingSm

        Rectangle {
            visible: root.picked.length > 0
            width: 16
            height: 16
            radius: 8
            color: root.picked.length > 0 ? root.picked : "transparent"
            border.width: 1
            border.color: Theme.c.shapeInspector.foregroundMuted
            anchors.verticalCenter: parent.verticalCenter
        }
        // Several dots while the shapes still have their own colours.
        Row {
            visible: root.picked.length === 0
            spacing: -4
            anchors.verticalCenter: parent.verticalCenter
            Repeater {
                model: ["#ffff1818", "#ffffd60a", "#ff00b5ff"]
                delegate: Rectangle {
                    required property string modelData
                    width: 12
                    height: 12
                    radius: 6
                    color: modelData
                }
            }
        }
        Text {
            text: qsTr("Colour")
            color: Theme.c.shapeInspector.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            anchors.verticalCenter: parent.verticalCenter
        }
        IconGlyph {
            glyph: Theme.icons.chevronDown
            iconSize: 12
            iconColor: Theme.c.shapeInspector.foregroundMuted
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: popup.open()
    }

    Popup {
        id: popup
        x: root.width - width
        y: root.height + 4
        width: 244
        padding: Theme.spacingLg
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

        background: Rectangle {
            color: Theme.c.themedContextMenu.background
            border.color: Theme.c.themedContextMenu.border
            border.width: Theme.c.themedContextMenu.borderWidth
            radius: Theme.c.themedContextMenu.radius
        }

        contentItem: Column {
            spacing: Theme.spacingMd

            ShapeSwatchFlow {
                width: popup.availableWidth
                currentHex: root.picked
                onPicked: hex => EditorState.libraryShapeColor = hex
            }
            Text {
                text: qsTr("Custom")
                color: Theme.c.shapeInspector.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }
            ColorSwatchField {
                hex: root.picked.length > 0 ? root.picked : "#ff00b5ff"
                tooltip: qsTr("Choose any colour")
                onEdited: value => EditorState.libraryShapeColor = value
            }
            ThemedButton {
                variant: "secondary"
                text: qsTr("Original colours")
                enabled: root.picked.length > 0
                onClicked: EditorState.libraryShapeColor = ""
            }
        }
    }
}
