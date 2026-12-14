import QtQuick
import Drift

Column {
    id: root
    property var inspector
    property alias contentField: contentSection.contentField
    width: parent ? parent.width : implicitWidth
    spacing: Theme.spacingMd
    visible: inspector.showFont || inspector.showSpacing || inspector.showContent

    TextInspectorContentSection {
        id: contentSection
        visible: inspector.showContent
        width: parent.width
        inspector: root.inspector
    }
    TextInspectorFontSection {
        visible: inspector.showFont && inspector.hasTextStyle
        width: parent.width
        inspector: root.inspector
    }
    // Dafin: open from the start, so letter spacing is one glance away, as in Filmora's toolbar.
    TextInspectorSpacingSection {
        visible: inspector.showSpacing && inspector.hasTextStyle
        expanded: true
        width: parent.width
        inspector: root.inspector
    }
    // Dafin: Filmora's text shapes and its Outline / Shadow / Glow / Background switches, on the
    // Text page rather than only in Style and Advanced.
    TextInspectorShapeSection {
        visible: inspector.mode === "" && inspector.textTab === "text" && inspector.hasTextStyle
        width: parent.width
        inspector: root.inspector
    }
    TextInspectorBorderShadowSection {
        visible: inspector.mode === "" && inspector.textTab === "text" && inspector.hasTextStyle
        width: parent.width
        inspector: root.inspector
    }
}
