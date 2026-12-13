import QtQuick
import Drift

// Dafin: the twelve shape colours as round swatches, shared by the Shapes tab's colour button and
// the shape inspector. A non-empty noneName puts a "no colour" swatch in front.
Flow {
    id: root

    // #AARRGGBB of the colour in use, empty for none of them.
    property string currentHex: ""
    property string noneName: ""
    property bool noneSelected: false
    signal picked(string hex)
    signal nonePicked()

    readonly property var swatchColours: [
        { "name": qsTr("White"), "hex": "#ffffffff" },
        { "name": qsTr("Grey"), "hex": "#ff9ca3af" },
        { "name": qsTr("Black"), "hex": "#ff000000" },
        { "name": qsTr("Red"), "hex": "#ffff1818" },
        { "name": qsTr("Orange"), "hex": "#ffff7a3d" },
        { "name": qsTr("Yellow"), "hex": "#ffffd60a" },
        { "name": qsTr("Green"), "hex": "#ff4ade80" },
        { "name": qsTr("Cyan"), "hex": "#ff00b5ff" },
        { "name": qsTr("Blue"), "hex": "#ff2563eb" },
        { "name": qsTr("Purple"), "hex": "#ffa061ff" },
        { "name": qsTr("Pink"), "hex": "#ffec4899" },
        { "name": qsTr("Brown"), "hex": "#ff92400e" }
    ]

    spacing: 8

    component Swatch: Rectangle {
        id: swatch

        property string name: ""
        property bool selected: false
        signal clicked()

        width: 30
        height: 30
        radius: width / 2
        border.width: selected ? 3 : 1
        border.color: selected || mouse.containsMouse ? Theme.c.shapeInspector.foreground
                                                      : Theme.c.shapeInspector.foregroundMuted
        scale: mouse.containsMouse ? 1.1 : 1
        Accessible.role: Accessible.Button
        Accessible.name: swatch.name
        Accessible.onPressAction: swatch.clicked()

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: swatch.clicked()
        }
        // Made on the first hover, like the other swatches' tooltips.
        Loader {
            id: tip
            readonly property bool want: mouse.containsMouse
            property bool made: false
            onWantChanged: if (want) made = true
            active: made
            sourceComponent: Component {
                ThemedToolTip {
                    parent: swatch
                    text: swatch.name
                    Component.onCompleted: visible = Qt.binding(() => tip.want)
                }
            }
        }
    }

    Swatch {
        visible: root.noneName.length > 0
        name: root.noneName
        color: "transparent"
        selected: root.noneSelected
        onClicked: root.nonePicked()

        IconGlyph {
            anchors.centerIn: parent
            glyph: Theme.icons.x
            iconSize: 14
            iconColor: Theme.c.shapeInspector.foreground
        }
    }
    Repeater {
        model: root.swatchColours
        delegate: Swatch {
            required property var modelData
            name: modelData.name
            color: modelData.hex
            selected: root.currentHex.toLowerCase() === modelData.hex
            onClicked: root.picked(modelData.hex)
        }
    }
}
