import QtQuick
import Drift

Column {
    property int clipDataRevision: 0
    id: depthSection
    // Effects that only use depth when it is there (the smart weather effects) need no prompt
    // where depth cannot be made, such as on an adjustment layer.
    visible: depthSection.usesDepthEffect
             && (depthSection.hostData.canDepth === true || !depthSection.allDepthOptional)
    width: parent.width
    spacing: Theme.spacingSm

    readonly property var hostData: {
        void clipDataRevision
        return EditorState.selectedClipData || ({})
    }
    readonly property bool usesDepthEffect: {
        void clipDataRevision
        const effects = EditorState.selectedClipEffects || []
        for (let i = 0; i < effects.length; i++) {
            if (effects[i].needsDepth === true)
                return true
        }
        return false
    }
    // True when every depth-reading effect on the clip works without depth too.
    readonly property bool allDepthOptional: {
        void clipDataRevision
        const effects = EditorState.selectedClipEffects || []
        for (let i = 0; i < effects.length; i++) {
            if (effects[i].needsDepth === true && effects[i].depthOptional !== true)
                return false
        }
        return true
    }

    Text {
        width: parent.width
        text: qsTr("Depth")
        color: Theme.c.effectsDepthSection.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    EffectsDepthPanel {
        width: parent.width
        // The media clip the depth belongs to; the selection may be the adjustment pinned
        // to it, which depth estimation redirects through.
        targetTrack: EditorState.selectedTrack
        targetClip: EditorState.selectedClip
        targetId: depthSection.hostData.depthClipId || ""
        hasDepth: depthSection.hostData.hasDepth === true
        canDepth: depthSection.hostData.canDepth === true
        cannotText: qsTr("Depth effects follow one clip's depth. Add this to a clip rather than to an adjustment layer.")
        missingText: depthSection.allDepthOptional
                     ? qsTr("These effects already read the picture by themselves. Estimating the clip's depth makes them exact: near things hide the distant rain, snow or fog. It runs in the background and takes roughly half a second per frame.")
                     : qsTr("These effects need the clip's depth, so it has to be estimated first. It runs in the background and takes roughly half a second per frame.")
    }
}
