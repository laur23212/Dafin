import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: how a script is read, shared by the Speech tab and AI › Text to speech: a style preset,
// expressiveness, pace, the pause at each line break, and the pronunciation list.
Column {
    id: root

    readonly property real exaggeration: expression.value
    readonly property var options: ({ "pace": pace.value, "linePauseMs": Math.round(linePause.value) })
    property bool showWords: false
    // Only Chatterbox has this control.
    property bool showExpressiveness: true

    // Starting points, not finished sounds: each one only sets the three sliders.
    readonly property var styles: [
        { "name": qsTr("Natural"), "expression": 0.5, "pace": 1.0, "pause": 250 },
        { "name": qsTr("Story"), "expression": 0.75, "pace": 0.9, "pause": 600 },
        { "name": qsTr("News"), "expression": 0.35, "pace": 1.05, "pause": 300 },
        { "name": qsTr("Promo"), "expression": 0.9, "pace": 1.1, "pause": 150 },
        { "name": qsTr("Calm"), "expression": 0.35, "pace": 0.85, "pause": 500 }
    ]

    function isStyle(style) {
        return Math.abs(expression.value - style.expression) < 0.01
                && Math.abs(pace.value - style.pace) < 0.01
                && Math.abs(linePause.value - style.pause) < 1
    }

    spacing: Theme.spacingMd

    ThemedLabel {
        text: qsTr("Style")
        size: "sm"
    }

    Flow {
        width: root.width
        spacing: Theme.spacingSm

        Repeater {
            model: root.styles

            ThemedChip {
                required property var modelData
                text: modelData.name
                selected: root.isStyle(modelData)
                onClicked: {
                    expression.value = modelData.expression
                    pace.value = modelData.pace
                    linePause.value = modelData.pause
                }
            }
        }
    }

    ThemedLabel {
        visible: root.showExpressiveness
        text: qsTr("Expressiveness: %1").arg(expression.value.toFixed(2))
        size: "sm"
    }

    ThemedSlider {
        id: expression
        visible: root.showExpressiveness
        width: root.width
        label: qsTr("Expressiveness")
        from: 0.25
        to: 2.0
        stepSize: 0.05
        value: EditorState.tts.lastExaggeration
    }

    ThemedLabel {
        text: qsTr("Pace: %1×").arg(pace.value.toFixed(2))
        size: "sm"
    }

    ThemedSlider {
        id: pace
        width: root.width
        label: qsTr("Pace")
        from: 0.7
        to: 1.4
        stepSize: 0.05
        value: EditorState.tts.lastPace
    }

    ThemedLabel {
        text: qsTr("Pause at each new line: %1 s").arg((linePause.value / 1000).toFixed(2))
        size: "sm"
    }

    ThemedSlider {
        id: linePause
        width: root.width
        label: qsTr("Pause at each new line")
        from: 0
        to: 1500
        stepSize: 50
        value: EditorState.tts.lastLinePauseMs
        valueFormatter: v => qsTr("%1 s").arg((v / 1000).toFixed(2))
    }

    AiHint {
        text: root.showExpressiveness
              ? qsTr("For a longer pause write [pause 1.5s] in the script. Higher expressiveness also tends to speak faster.")
              : qsTr("For a longer pause write [pause 1.5s] in the script.")
    }

    ThemedChip {
        text: qsTr("Pronunciation")
        selected: root.showWords
        onClicked: root.showWords = !root.showWords
    }

    ThemedTextArea {
        width: root.width
        height: 84
        visible: root.showWords
        text: EditorState.tts.pronunciations
        placeholderText: qsTr("One per line: written = how to say it")
        onTextChanged: EditorState.tts.pronunciations = text
    }
}
