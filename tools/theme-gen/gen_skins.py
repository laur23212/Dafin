"""Writes the new Dafin Premium QML themes into resources/themes/bundled.

Each theme is a folder: theme.json (a full Premium palette on top of Dafin Premium or Dafin Premium
Light, plus its own corner radii) and qml/<Slot>.qml. Shared slot shapes come from skin_common;
the start screen, progress bar, slider handle and switch knob are each theme's own, with its own
motion.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import skin_common as sc  # noqa: E402
from gen_palettes import dark_palette, light_palette  # noqa: E402

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
BUNDLED = os.path.join(ROOT, 'resources/themes/bundled')

THEMES = []


def theme(**kw):
    THEMES.append(kw)
    return kw


# Pseudo-random numbers per delegate, the same on every run.
R1 = 'Math.abs(Math.sin(index * 12.9898 + {s}) * 43758.5453) % 1'
R2 = 'Math.abs(Math.sin(index * 78.233 + {s}) * 12543.1234) % 1'
R3 = 'Math.abs(Math.sin(index * 39.425 + {s}) * 24634.6345) % 1'


def rnd(seed):
    return dict(r1=R1.format(s=seed), r2=R2.format(s=seed), r3=R3.format(s=seed))


# =================================================================================================
# 1. Sakura Bloom: cute, light pink. Petals drift down the start screen; candy-striped progress;
#    a heart in the slider knob; the switch knob shows a heart when on.
# =================================================================================================
r = rnd(3.1)
theme(
    id='dafin-premium-qml-sakura-bloom', label='Sakura Bloom', group='Cute & Cozy', variant='light',
    palette=dict(hue=338, sat=0.60, primary='#E4508C', end='#FF9BC2', page=0.968),
    radius=dict(xs=8, sm=12, md=16, lg=22, pill=999),
    what='soft pink cards, falling petals and little hearts',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#FFF8FB" }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // Three soft blossoms of light that breathe slowly.
    Repeater {
        model: 3
        delegate: Rectangle {
            id: bloom
            required property int index
            width: Math.min(root.width, root.height) * (0.75 - index * 0.15)
            height: width
            radius: width / 2
            x: index === 0 ? -width * 0.3 : (index === 1 ? root.width - width * 0.65 : root.width * 0.35)
            y: index === 0 ? -height * 0.35 : (index === 1 ? root.height - height * 0.6 : root.height * 0.55)
            color: index === 1 ? "#FFE0EC" : "#FFD1E3"
            opacity: 0.55
            SequentialAnimation on scale {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: 0.94; to: 1.06; duration: 5200 + bloom.index * 900; easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.06; to: 0.94; duration: 5200 + bloom.index * 900; easing.type: Easing.InOutSine }
            }
        }
    }

    // Petals that drift down, sway and turn.
    Repeater {
        model: 36
        delegate: Item {
            id: petal
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            readonly property real r3: %(r3)s
            property real fall: 0
            property real sway: 0
            width: 9 + petal.r3 * 9
            height: width * 0.66
            x: petal.r1 * root.width + petal.sway
            y: -30 + petal.fall
            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: petal.index %% 3 === 0 ? "#F59CBD" : (petal.index %% 3 === 1 ? "#FBC3D6" : "#EF7FAA")
                opacity: 0.85
            }
            // The notch at the tip of a cherry petal.
            Rectangle {
                width: parent.height * 0.42
                height: width
                radius: width / 2
                x: parent.width - width * 0.6
                y: (parent.height - height) / 2
                color: "#FFF6FA"
            }
            SequentialAnimation on fall {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: petal.r2 * 9000 }
                NumberAnimation { from: 0; to: root.height + 60; duration: 9000 + petal.r3 * 7000; easing.type: Easing.Linear }
            }
            SequentialAnimation on sway {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -24; to: 24; duration: 2600 + petal.r1 * 1800; easing.type: Easing.InOutSine }
                NumberAnimation { from: 24; to: -24; duration: 2600 + petal.r1 * 1800; easing.type: Easing.InOutSine }
            }
            RotationAnimation on rotation {
                running: root.animated
                loops: Animation.Infinite
                from: 0
                to: petal.index %% 2 === 0 ? 360 : -360
                duration: 5000 + petal.r2 * 5000
            }
        }
    }
}
''' % r,
    progress_decor=dict(
        fill_decor='''
        // Candy stripes that march along the fill.
        Item {
            id: stripes
            width: root.width + 24
            height: parent.height
            x: 0
            Repeater {
                model: Math.ceil(stripes.width / 12) + 1
                delegate: Rectangle {
                    required property int index
                    x: index * 12
                    y: -stripes.height
                    width: 5
                    height: stripes.height * 3
                    rotation: 30
                    color: "#55FFFFFF"
                }
            }
            NumberAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                from: -12
                to: 0
                duration: 600
            }
        }''',
        end_decor='''
    // A little glowing bead at the end of the fill, beating like a heart.
    Rectangle {
        visible: !root.indeterminate && fill.width > root.height
        width: root.height + 4
        height: width
        radius: width / 2
        x: fill.width - width + 2
        y: (root.height - height) / 2
        color: "#FFFFFF"
        border.width: 2
        border.color: Theme.primary
        SequentialAnimation on scale {
            running: root.animated && !root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: 1.0; to: 1.25; duration: 180; easing.type: Easing.OutQuad }
            NumberAnimation { from: 1.25; to: 1.0; duration: 260; easing.type: Easing.InQuad }
            NumberAnimation { from: 1.0; to: 1.15; duration: 160; easing.type: Easing.OutQuad }
            NumberAnimation { from: 1.15; to: 1.0; duration: 240; easing.type: Easing.InQuad }
            PauseAnimation { duration: 700 }
        }
    }''',
        root_clip='false', track='"#F6D9E5"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // Pink halo while hovering or dragging.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Theme.primary
        opacity: root.pressed ? 0.26 : (root.hovered ? 0.14 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#FFFFFF"
        border.width: 2
        border.color: Theme.primary
    }

    // A small heart: a turned square and two circles.
    Item {
        id: heart
        anchors.centerIn: parent
        width: parent.width * 0.46
        height: width
        scale: root.pressed ? 1.25 : 1.0
        Behavior on scale {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 3 }
        }
        Rectangle {
            width: heart.width * 0.62
            height: width
            x: (heart.width - width) / 2
            y: heart.height * 0.34
            rotation: 45
            color: Theme.primary
        }
        Rectangle {
            width: heart.width * 0.56
            height: width
            radius: width / 2
            x: heart.width * 0.02
            y: heart.height * 0.12
            color: Theme.primary
        }
        Rectangle {
            width: heart.width * 0.56
            height: width
            radius: width / 2
            x: heart.width * 0.42
            y: heart.height * 0.12
            color: Theme.primary
        }
    }
}
''',
    switch=dict(knob='''        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "#FFFFFF"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.06)
        }
        Text {
            anchors.centerIn: parent
            text: "\\u2665"
            color: Theme.primary
            font.pixelSize: Math.max(8, parent.height * 0.7)
            opacity: root.on ? 1 : 0
            scale: root.on ? 1 : 0.3
            Behavior on opacity {
                NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
            Behavior on scale {
                NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 3 }
            }
        }''', off='"#F3DCE6"', overshoot='2.0'),
    checkbox=dict(radius='6'),
    header_extra='''
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00F59CBD" }
            GradientStop { position: 0.5; color: Theme.primary }
            GradientStop { position: 1.0; color: "#00F59CBD" }
        }
    }''',
)

# =================================================================================================
# 2. Pastel Dream: cute and playful, lavender to mint. Bubbles float up the start screen;
#    a pastel rainbow progress bar with bubbles inside.
# =================================================================================================
r = rnd(7.7)
theme(
    id='dafin-premium-qml-pastel-dream', label='Pastel Dream', group='Cute & Cozy', variant='light',
    palette=dict(hue=256, sat=0.55, primary='#8A6CFF', end='#4FCDBF', page=0.966),
    radius=dict(xs=8, sm=12, md=16, lg=22, pill=999),
    what='lavender and mint, floating bubbles and a pastel rainbow',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F7F3FF" }
        GradientStop { position: 0.55; color: "#F1F7FF" }
        GradientStop { position: 1.0; color: "#EEFBF7" }
    }

    // Bubbles that rise and wobble, each a soft pastel.
    Repeater {
        model: 26
        delegate: Item {
            id: bubble
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            readonly property real r3: %(r3)s
            readonly property color tint: bubble.index %% 4 === 0 ? "#B9A8FF" : (bubble.index %% 4 === 1 ? "#9EE6D8"
                                         : (bubble.index %% 4 === 2 ? "#FFC6E2" : "#A9D8FF"))
            property real rise: 0
            property real wobble: 0
            width: 14 + bubble.r3 * 46
            height: width
            x: bubble.r1 * root.width + bubble.wobble
            y: root.height + 10 - bubble.rise
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: Qt.rgba(bubble.tint.r, bubble.tint.g, bubble.tint.b, 0.28)
                border.width: 1.5
                border.color: Qt.rgba(bubble.tint.r, bubble.tint.g, bubble.tint.b, 0.75)
            }
            // The highlight that makes it a bubble.
            Rectangle {
                width: parent.width * 0.26
                height: width * 0.7
                radius: height / 2
                x: parent.width * 0.2
                y: parent.height * 0.18
                rotation: -30
                color: "#CCFFFFFF"
            }
            SequentialAnimation on rise {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: bubble.r2 * 7000 }
                NumberAnimation { from: 0; to: root.height + 80; duration: 11000 + bubble.r3 * 8000; easing.type: Easing.InOutQuad }
            }
            SequentialAnimation on wobble {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -14; to: 14; duration: 1900 + bubble.r1 * 1400; easing.type: Easing.InOutSine }
                NumberAnimation { from: 14; to: -14; duration: 1900 + bubble.r1 * 1400; easing.type: Easing.InOutSine }
            }
        }
    }
}
''' % r,
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 0.35; color: "#8FC8FF" }
            GradientStop { position: 0.7; color: "#7FE0CF" }
            GradientStop { position: 1.0; color: "#FFC07A" }''',
        fill_decor='''
        // Tiny bubbles drifting along the fill.
        Repeater {
            model: 6
            delegate: Rectangle {
                id: dot
                required property int index
                property real run: 0
                width: Math.max(3, root.height * 0.55)
                height: width
                radius: width / 2
                y: (root.height - height) / 2
                x: -width + dot.run
                color: "#99FFFFFF"
                SequentialAnimation on run {
                    running: root.animated && fill.visible && fill.width > 2
                    loops: Animation.Infinite
                    PauseAnimation { duration: dot.index * 420 }
                    NumberAnimation { from: 0; to: fill.width + dot.width; duration: 2500; easing.type: Easing.InOutSine }
                }
            }
        }''', track='"#E6E1F7"', sweep_ms=1300),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#B9A8FF"
        opacity: root.pressed ? 0.3 : (root.hovered ? 0.18 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A pastel ring (lavender to mint) around a white centre.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        rotation: root.pressed ? 180 : 0
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 1.0; color: "#6ED9C8" }
        }
        Behavior on rotation {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutBack }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width - 6
        height: width
        radius: width / 2
        color: "#FFFFFF"
    }
}
''',
    switch=dict(on_a='"#A792FF"', on_b='"#6ED9C8"', off='"#E6E1F7"', overshoot='2.0'),
    checkbox=dict(radius='6', on_a='"#A792FF"', on_b='"#6ED9C8"', tick='"#FFFFFF"'),
    header_extra='''
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 0.35; color: "#8FC8FF" }
            GradientStop { position: 0.7; color: "#7FE0CF" }
            GradientStop { position: 1.0; color: "#FFC07A" }
        }
        opacity: 0.8
    }''',
)

# =================================================================================================
# 3. Executive: serious professional, light. Crisp corners, hairlines, a fine grid with a slow
#    light on the start screen, a measured progress bar with ticks, fader-cap slider handles.
# =================================================================================================
theme(
    id='dafin-premium-qml-executive', label='Executive', group='Professional', variant='light',
    palette=dict(hue=222, sat=0.14, primary='#1E3A8A', end='#2F62D9', page=0.958, glow='#2F62D9',
                 focus='#2F62D9'),
    radius=dict(xs=3, sm=5, md=7, lg=10, pill=999),
    what='crisp corners, hairlines and calm, measured motion',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    color: Theme.appBackground

    // A fine drafting grid.
    Repeater {
        model: Math.ceil(root.width / 48) + 1
        delegate: Rectangle {
            required property int index
            x: index * 48
            width: 1
            height: root.height
            color: index % 4 === 0 ? "#141E3A8A" : "#0A1E3A8A"
        }
    }
    Repeater {
        model: Math.ceil(root.height / 48) + 1
        delegate: Rectangle {
            required property int index
            y: index * 48
            height: 1
            width: root.width
            color: index % 4 === 0 ? "#141E3A8A" : "#0A1E3A8A"
        }
    }

    // A slow band of light that crosses the grid.
    Rectangle {
        id: band
        width: root.width * 0.35
        height: root.height * 2
        y: -root.height * 0.5
        rotation: 18
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 0.5; color: "#B3FFFFFF" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
        SequentialAnimation on x {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -band.width * 1.5; to: root.width + band.width; duration: 9000; easing.type: Easing.InOutSine }
            PauseAnimation { duration: 4000 }
        }
    }

    // A navy rule along the top, the one bold line on the page.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 3
        color: Theme.primary
    }
}
''',
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.exportGlow }''',
        track_extra='''
    // Ticks at every tenth, like a ruler.
    Repeater {
        model: 9
        delegate: Rectangle {
            required property int index
            x: root.width * (index + 1) / 10
            width: 1
            height: root.height
            color: "#33000000"
        }
    }''',
        fill_decor=sc.shine('#40FFFFFF', 2400, 1200), radius='2', track='Theme.panelMuted'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A fader cap: an upright rounded block with a grip line.
    Rectangle {
        anchors.centerIn: parent
        width: Math.round(parent.width * 0.62)
        height: parent.height
        radius: 3
        color: "#FFFFFF"
        border.width: 1
        border.color: root.pressed || root.hovered ? Theme.primary : Theme.panelBorder
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width - 4
            height: 2
            color: Theme.primary
        }
    }
}
''',
    switch=dict(radius='5', knob_radius='3', overshoot='0.6', off='Theme.panelMuted',
                on_a='Theme.primary', on_b='Theme.primary'),
    checkbox=dict(radius='3', on_a='Theme.primary', on_b='Theme.primary', tick='"#FFFFFF"'),
    button=dict(fill_a='Theme.primary', fill_b='Theme.primary', sheen='false'),
    card=dict(top=1.0, bottom=1.0, sheen=False),
    header_extra=sc.HAIRLINE,
)

# =================================================================================================
# 4. Carbon Pro: serious professional, dark. Carbon weave on the start screen, an LED segment
#    meter for progress, fader caps with a lit groove.
# =================================================================================================
theme(
    id='dafin-premium-qml-carbon-pro', label='Carbon Pro', group='Professional', variant='dark',
    palette=dict(hue=220, sat=0.06, primary='#3D8BFF', end='#22D3EE', levels=(0.040, 0.070, 0.100)),
    radius=dict(xs=3, sm=5, md=8, lg=11, pill=999),
    what='carbon weave, LED meters and fader caps',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.12) }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // The weave: two sets of fine diagonal lines.
    Item {
        anchors.fill: parent
        opacity: 0.5
        Repeater {
            model: Math.ceil((root.width + root.height) / 14)
            delegate: Rectangle {
                required property int index
                x: index * 14 - root.height
                y: -root.height * 0.25
                width: 2
                height: root.height * 1.6
                rotation: 45
                color: "#08FFFFFF"
            }
        }
        Repeater {
            model: Math.ceil((root.width + root.height) / 14)
            delegate: Rectangle {
                required property int index
                x: index * 14 - root.height
                y: -root.height * 0.25
                width: 2
                height: root.height * 1.6
                rotation: -45
                color: "#06FFFFFF"
            }
        }
    }

    // A blue glow that rises from the bottom edge and settles.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.height * 0.45
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#003D8BFF" }
            GradientStop { position: 1.0; color: "#223D8BFF" }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.6; to: 1.0; duration: 4200; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.6; duration: 4200; easing.type: Easing.InOutSine }
        }
    }

    // A thin scan line that passes down the screen now and then.
    Rectangle {
        id: scan
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        y: -2
        color: "#553D8BFF"
        SequentialAnimation on y {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -2; to: root.height + 2; duration: 6000; easing.type: Easing.InOutQuad }
            PauseAnimation { duration: 5000 }
        }
    }
}
''',
    progress_full='''Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int segment: 7
    readonly property int count: Math.max(1, Math.floor((root.width + 2) / (root.segment + 2)))
    property real lit: root.fraction * root.count
    property real scanAt: -1

    Behavior on lit {
        enabled: root.animated
        NumberAnimation { duration: 250; easing.type: Easing.OutCubic }
    }

    radius: 2
    color: "#0B0D10"
    border.width: 1
    border.color: Theme.panelBorder
    clip: true

    // LED segments, blue to cyan; the lit ones glow, the rest stay dark.
    Row {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 2
        Repeater {
            model: root.count
            delegate: Rectangle {
                required property int index
                readonly property real t: root.count > 1 ? index / (root.count - 1) : 0
                readonly property bool near: Math.abs(index - root.scanAt) < 1.2
                readonly property bool lit: root.indeterminate ? Math.abs(index - root.scanAt) < 2.5 : index < Math.round(root.lit)
                width: root.segment
                height: parent.height
                radius: 1
                color: !lit ? "#1A1F27"
                            : (near ? "#E6FBFF"
                                    : Qt.rgba(0.239 + (0.133 - 0.239) * t, 0.545 + (0.827 - 0.545) * t, 1.0 + (0.933 - 1.0) * t, 1))
            }
        }
    }

    // A bright scan that runs across the lit part (or the whole meter while the length is unknown).
    NumberAnimation on scanAt {
        running: root.animated && (root.indeterminate || root.lit > 1)
        loops: Animation.Infinite
        from: -3
        to: root.indeterminate ? root.count + 3 : Math.max(1, root.lit) + 3
        duration: root.indeterminate ? 1200 : 1600
    }
}
''',
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A machined fader cap with a groove that lights while it is held.
    Rectangle {
        anchors.centerIn: parent
        width: Math.round(parent.width * 0.62)
        height: parent.height
        radius: 2
        border.width: 1
        border.color: root.hovered || root.pressed ? Theme.primary : "#3A404B"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#4A505C" }
            GradientStop { position: 0.5; color: "#2B3038" }
            GradientStop { position: 1.0; color: "#1E2228" }
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width - 3
            height: 2
            color: root.pressed ? "#22D3EE" : (root.hovered ? Theme.primary : "#C8CDD6")
            Behavior on color {
                ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
        }
    }
}
''',
    switch=dict(radius='4', overshoot='0.5', off='"#14171C"', on_a='"#0F2E5C"', on_b='"#0F2E5C"',
                on_border='Theme.primary',
                knob='''        Rectangle {
            anchors.fill: parent
            radius: 3
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#5A606C" }
                GradientStop { position: 1.0; color: "#2B3038" }
            }
            border.width: 1
            border.color: "#1A1D22"
        }
        // The LED: grey when off, cyan and glowing when on.
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.38
            height: width
            radius: width / 2
            color: root.on ? "#22D3EE" : "#3A404B"
            Behavior on color {
                ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.9
            height: width
            radius: width / 2
            color: "#22D3EE"
            opacity: root.on ? 0.22 : 0
            Behavior on opacity {
                NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
        }'''),
    checkbox=dict(radius='3', on_a='Theme.primary', on_b='"#2A6FE0"', tick='"#FFFFFF"'),
    button=dict(sheen='true', sheen_color='#40FFFFFF'),
    card=dict(top=1.06, bottom=1.08, sheen=True, sheen_alpha=0.05),
    header_extra=sc.HAIRLINE,
)

# =================================================================================================
# 5. Super 8: nostalgic film. Film strips roll across the start screen under a flickering
#    projector light; the progress bar is film advancing; the slider knob is a turning reel.
# =================================================================================================
r = rnd(5.3)
theme(
    id='dafin-premium-qml-super-8', label='Super 8', group='Vintage', variant='dark',
    palette=dict(hue=230, sat=0.04, primary='#F2B544', end='#E8743B', levels=(0.050, 0.085, 0.120)),
    palette_extra=dict(foreground='#F3EBDD', panelForeground='#F3EBDD', accentForeground='#FFF7EA',
                       panelAccentForeground='#FFF7EA', mutedForeground='#A9A196'),
    radius=dict(xs=4, sm=7, md=10, lg=14, pill=999),
    what='film strips, projector flicker and turning reels',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    color: "#0E0E10"

    // The projector's light: a warm cone from the top that flickers a little.
    Rectangle {
        id: beam
        width: root.width * 0.9
        height: root.height * 1.1
        x: (root.width - width) / 2
        y: -root.height * 0.05
        radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#26F2D9A8" }
            GradientStop { position: 0.7; color: "#08F2D9A8" }
            GradientStop { position: 1.0; color: "#00F2D9A8" }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { to: 0.82; duration: 90 }
            NumberAnimation { to: 1.0; duration: 140 }
            PauseAnimation { duration: 900 }
            NumberAnimation { to: 0.9; duration: 70 }
            NumberAnimation { to: 1.0; duration: 120 }
            PauseAnimation { duration: 1600 }
        }
    }

    // Dust in the beam.
    Repeater {
        model: 40
        delegate: Rectangle {
            id: speck
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            width: 1.5 + speck.r2 * 1.5
            height: width
            radius: width / 2
            color: "#F3EBDD"
            x: speck.r1 * root.width
            y: speck.r2 * root.height
            opacity: 0
            SequentialAnimation on opacity {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: speck.r1 * 3000 }
                NumberAnimation { to: 0.55; duration: 400 }
                NumberAnimation { to: 0; duration: 900 }
                PauseAnimation { duration: 1500 + speck.r2 * 2500 }
            }
        }
    }

    // Two film strips that roll the opposite ways along the top and bottom.
    Repeater {
        model: 2
        delegate: Item {
            id: strip
            required property int index
            readonly property real frame: 92
            width: root.width + strip.frame * 2
            height: 70
            y: strip.index === 0 ? root.height * 0.08 : root.height * 0.92 - height
            property real roll: 0
            x: strip.index === 0 ? -strip.frame + strip.roll : -strip.roll
            Rectangle {
                anchors.fill: parent
                color: "#16120C"
            }
            Repeater {
                model: Math.ceil(strip.width / strip.frame) + 1
                delegate: Item {
                    id: cell
                    required property int index
                    x: cell.index * strip.frame
                    width: strip.frame
                    height: strip.height
                    // The picture in each frame: an amber-to-rose wash.
                    Rectangle {
                        x: 8
                        y: 14
                        width: parent.width - 16
                        height: parent.height - 28
                        radius: 3
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: cell.index %% 2 === 0 ? "#3A2A14" : "#2E1E1A" }
                            GradientStop { position: 1.0; color: cell.index %% 2 === 0 ? "#21180D" : "#1C1310" }
                        }
                    }
                    // Sprocket holes, top and bottom.
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            x: 6 + index * 22
                            y: 3
                            width: 10
                            height: 7
                            radius: 2
                            color: "#0E0E10"
                        }
                    }
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            x: 6 + index * 22
                            y: cell.height - 10
                            width: 10
                            height: 7
                            radius: 2
                            color: "#0E0E10"
                        }
                    }
                }
            }
            NumberAnimation on roll {
                running: root.animated
                loops: Animation.Infinite
                from: 0
                to: strip.frame
                duration: 2400
            }
            opacity: 0.85
        }
    }

    // Vignette.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#99000000" }
            GradientStop { position: 0.25; color: "#00000000" }
            GradientStop { position: 0.75; color: "#00000000" }
            GradientStop { position: 1.0; color: "#99000000" }
        }
    }
}
''' % r,
    progress_decor=dict(
        fill_decor='''
        // Sprocket holes passing by: the film is advancing.
        Item {
            id: film
            width: root.width + 16
            height: parent.height
            Repeater {
                model: Math.ceil(film.width / 8) + 1
                delegate: Rectangle {
                    required property int index
                    x: index * 8 + 2
                    y: (film.height - height) / 2
                    width: 3
                    height: Math.max(2, film.height * 0.4)
                    radius: 1
                    color: "#66140E06"
                }
            }
            NumberAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                from: -8
                to: 0
                duration: 320
            }
        }''', radius='2', track='"#26231E"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))
    readonly property real position: control && control.visualPosition !== undefined ? control.visualPosition : 0

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Theme.primary
        opacity: root.pressed ? 0.25 : (root.hovered ? 0.13 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A film reel that turns as the value moves.
    Rectangle {
        id: reel
        anchors.fill: parent
        radius: width / 2
        color: "#F3EBDD"
        border.width: 2
        border.color: Theme.primary
        rotation: root.position * 720
        Repeater {
            model: 3
            delegate: Rectangle {
                required property int index
                width: reel.width * 0.24
                height: width
                radius: width / 2
                color: "#2A251E"
                x: reel.width / 2 + Math.cos(index * 2.0944) * reel.width * 0.24 - width / 2
                y: reel.height / 2 + Math.sin(index * 2.0944) * reel.height * 0.24 - height / 2
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: reel.width * 0.16
            height: width
            radius: width / 2
            color: Theme.primary
        }
    }
}
''',
    switch=dict(off='"#26231E"', overshoot='1.2',
                knob='''        Rectangle {
            id: switchReel
            anchors.fill: parent
            radius: width / 2
            color: "#F3EBDD"
            rotation: root.on ? 240 : 0
            Behavior on rotation {
                NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutCubic }
            }
            Repeater {
                model: 3
                delegate: Rectangle {
                    required property int index
                    width: switchReel.width * 0.22
                    height: width
                    radius: width / 2
                    color: "#3A3329"
                    x: switchReel.width / 2 + Math.cos(index * 2.0944) * switchReel.width * 0.23 - width / 2
                    y: switchReel.height / 2 + Math.sin(index * 2.0944) * switchReel.height * 0.23 - height / 2
                }
            }
        }'''),
    checkbox=dict(radius='4'),
    header_extra='''
    // A strip of sprocket holes along the foot of the header.
    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        anchors.leftMargin: 6
        spacing: 9
        clip: true
        opacity: 0.35
        Repeater {
            model: 160
            delegate: Rectangle {
                width: 5
                height: 3
                radius: 1
                color: Theme.primary
            }
        }
    }''',
)

# =================================================================================================
# 6. Polaroid: nostalgic, light and warm. Instant photos drop onto the start screen and develop;
#    the classic rainbow stripe runs under the header and fills the progress bar.
# =================================================================================================
r = rnd(9.2)
RAINBOW = '''            GradientStop { position: 0.0; color: "#E2493B" }
            GradientStop { position: 0.199; color: "#E2493B" }
            GradientStop { position: 0.2; color: "#F08A2C" }
            GradientStop { position: 0.399; color: "#F08A2C" }
            GradientStop { position: 0.4; color: "#F4C430" }
            GradientStop { position: 0.599; color: "#F4C430" }
            GradientStop { position: 0.6; color: "#5BAA4A" }
            GradientStop { position: 0.799; color: "#5BAA4A" }
            GradientStop { position: 0.8; color: "#2F7FC1" }
            GradientStop { position: 1.0; color: "#2F7FC1" }'''
theme(
    id='dafin-premium-qml-polaroid', label='Polaroid', group='Vintage', variant='light',
    palette=dict(hue=40, sat=0.32, primary='#2F7FC1', end='#5BAA4A', page=0.935, ink='#2B2622'),
    palette_extra=dict(panelBackground='#FFFDF8', raisedBackground='#FFFEFA'),
    radius=dict(xs=3, sm=5, md=8, lg=10, pill=999),
    what='cream paper, instant photos and the rainbow stripe',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#FAF5EC" }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // The rainbow stripe across the page.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: root.height * 0.82
        height: 10
        opacity: 0.7
        gradient: Gradient {
            orientation: Gradient.Horizontal
%(rainbow)s
        }
    }

    // Instant photos that drop in, tilt and develop from dark to colour.
    Repeater {
        model: 7
        delegate: Item {
            id: photo
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            readonly property real tilt: -12 + photo.r2 * 24
            readonly property color picture: photo.index %% 5 === 0 ? "#E9A06A" : (photo.index %% 5 === 1 ? "#7FB2D9"
                                            : (photo.index %% 5 === 2 ? "#9CC98A" : (photo.index %% 5 === 3 ? "#E7C46A" : "#D98AA6")))
            property real develop: 0
            property real drop: 0
            width: Math.min(150, root.width * 0.15)
            height: width * 1.18
            x: root.width * (0.06 + photo.index * 0.13) + photo.r1 * 20
            y: root.height * (0.22 + (photo.index %% 2) * 0.22) - 40 * (1 - photo.drop)
            rotation: photo.tilt * photo.drop
            opacity: photo.drop
            // Shadow.
            Rectangle {
                x: 3
                y: 5
                width: parent.width
                height: parent.height
                radius: 3
                color: "#1F3A2A10"
            }
            Rectangle {
                anchors.fill: parent
                radius: 3
                color: "#FFFFFF"
                border.width: 1
                border.color: "#E7DFD2"
            }
            // The picture, dark until it develops.
            Rectangle {
                x: parent.width * 0.07
                y: parent.width * 0.07
                width: parent.width * 0.86
                height: width
                color: Qt.rgba(0.17 + (photo.picture.r - 0.17) * photo.develop,
                               0.16 + (photo.picture.g - 0.16) * photo.develop,
                               0.15 + (photo.picture.b - 0.15) * photo.develop, 1)
                Rectangle {
                    width: parent.width * 0.3
                    height: width
                    radius: width / 2
                    x: parent.width * 0.58
                    y: parent.height * 0.14
                    color: "#FFF4D6"
                    opacity: 0.8 * photo.develop
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: parent.height * 0.35
                    color: Qt.darker(photo.picture, 1.35)
                    opacity: photo.develop
                }
            }
            SequentialAnimation {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: photo.index * 900 }
                NumberAnimation { target: photo; property: "drop"; from: 0; to: 1; duration: 700; easing.type: Easing.OutBack }
                NumberAnimation { target: photo; property: "develop"; from: 0; to: 1; duration: 3200; easing.type: Easing.InOutQuad }
                PauseAnimation { duration: 9000 }
                ParallelAnimation {
                    NumberAnimation { target: photo; property: "drop"; to: 0; duration: 600; easing.type: Easing.InQuad }
                    NumberAnimation { target: photo; property: "develop"; to: 0; duration: 600 }
                }
                PauseAnimation { duration: (6 - photo.index) * 900 + 600 }
            }
        }
    }
}
''' % dict(r, rainbow=RAINBOW.replace('            ', '            ')),
    progress_decor=dict(stops=RAINBOW, fill_decor=sc.shine('#59FFFFFF', 2000, 600), radius='2',
                        track='"#EAE3D6"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A camera lens: cream ring, dark glass, a glint that turns while it is held.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#FFFDF8"
        border.width: 1
        border.color: root.hovered || root.pressed ? Theme.primary : "#CFC6B8"
    }
    Rectangle {
        id: glass
        anchors.centerIn: parent
        width: parent.width * 0.62
        height: width
        radius: width / 2
        color: "#2B2622"
        rotation: root.pressed ? 90 : 0
        Behavior on rotation {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutCubic }
        }
        Rectangle {
            width: glass.width * 0.32
            height: width
            radius: width / 2
            x: glass.width * 0.18
            y: glass.height * 0.16
            color: "#B3FFFFFF"
        }
    }
}
''',
    switch=dict(on_a='"#2F7FC1"', on_b='"#5BAA4A"', off='"#EAE3D6"', overshoot='1.2'),
    checkbox=dict(radius='3', on_a='"#2F7FC1"', on_b='"#2F7FC1"', tick='"#FFFFFF"'),
    button=dict(sheen='true'),
    card=dict(top=1.0, bottom=1.0, sheen=False),
    header_extra='''
    // The rainbow stripe.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 3
        gradient: Gradient {
            orientation: Gradient.Horizontal
%s
        }
    }''' % RAINBOW,
)

# =================================================================================================
# 7. Neon Drive: synthwave for gamers and night owls. A neon grid races toward a striped sun;
#    glowing tubes everywhere.
# =================================================================================================
r = rnd(1.9)
theme(
    id='dafin-premium-qml-neon-drive', label='Neon Drive', group='Gaming & Neon', variant='dark',
    palette=dict(hue=258, sat=0.45, primary='#FF3DAE', end='#26E0FF', levels=(0.045, 0.080, 0.115)),
    radius=dict(xs=4, sm=8, md=12, lg=16, pill=999),
    what='a racing neon grid, a striped sun and glowing tubes',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property real horizon: root.height * 0.58
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#07041A" }
        GradientStop { position: 0.58; color: "#2A0B3D" }
        GradientStop { position: 0.581; color: "#0B0620" }
        GradientStop { position: 1.0; color: "#05030F" }
    }

    // Stars.
    Repeater {
        model: 60
        delegate: Rectangle {
            id: star
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            x: star.r1 * root.width
            y: star.r2 * root.horizon * 0.85
            width: star.index %% 9 === 0 ? 2 : 1
            height: width
            color: "#FFFFFF"
            opacity: 0.3 + star.r2 * 0.5
        }
    }

    // The sun, cut by bands.
    Item {
        id: sun
        width: Math.min(root.width, root.height) * 0.42
        height: width
        x: (root.width - width) / 2
        y: root.horizon - height * 0.62
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#FFE36E" }
                GradientStop { position: 0.55; color: "#FF7AA8" }
                GradientStop { position: 1.0; color: "#C2338F" }
            }
        }
        Repeater {
            model: 6
            delegate: Rectangle {
                required property int index
                width: sun.width
                height: 2 + index * 1.4
                y: sun.height * 0.5 + index * sun.height * 0.08
                color: "#2A0B3D"
            }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.88; to: 1.0; duration: 2600; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.88; duration: 2600; easing.type: Easing.InOutSine }
        }
    }

    // The floor grid: verticals fan out from the vanishing point, horizontals race toward you.
    Item {
        id: floor
        x: 0
        y: root.horizon
        width: root.width
        height: root.height - root.horizon
        clip: true
        Repeater {
            model: 23
            delegate: Rectangle {
                required property int index
                readonly property real spread: (index - 11) / 11
                width: 1.5
                height: floor.height * 1.5
                x: floor.width / 2 + spread * floor.width * 0.25
                y: 0
                transformOrigin: Item.Top
                rotation: -spread * 62
                color: "#C026E0FF"
            }
        }
        property real phase: 0
        Repeater {
            model: 10
            delegate: Rectangle {
                required property int index
                readonly property real t: (index + floor.phase) / 10
                width: floor.width
                height: 1 + t * 2
                y: floor.height * t * t
                color: "#FF3DAE"
                opacity: 0.25 + t * 0.75
            }
        }
        NumberAnimation on phase {
            running: root.animated
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 900
        }
    }

    // The horizon glows.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: root.horizon - 1
        height: 2
        color: "#FF3DAE"
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: root.horizon - 24
        height: 48
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00FF3DAE" }
            GradientStop { position: 0.5; color: "#44FF3DAE" }
            GradientStop { position: 1.0; color: "#00FF3DAE" }
        }
    }
}
''' % r,
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: "#FF3DAE" }
            GradientStop { position: 1.0; color: "#26E0FF" }''',
        track_extra='''
    // The glow of the tube, pulsing gently under the fill.
    Rectangle {
        visible: !root.indeterminate && fill.width > 2
        x: -3
        y: -3
        width: fill.width + 6
        height: root.height + 6
        radius: height / 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#66FF3DAE" }
            GradientStop { position: 1.0; color: "#6626E0FF" }
        }
        SequentialAnimation on opacity {
            running: root.animated && !root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: 0.35; to: 0.85; duration: 900; easing.type: Easing.InOutSine }
            NumberAnimation { from: 0.85; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
        }
    }''',
        fill_decor=sc.shine('#88FFFFFF', 1400, 200), root_clip='false', track='"#1C1233"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A neon ring with a hot glow.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + (root.pressed ? 14 : 8)
        height: width
        radius: width / 2
        color: "#FF3DAE"
        opacity: root.pressed ? 0.35 : (root.hovered ? 0.25 : 0.12)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on width {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#12091F"
        border.width: 2
        border.color: root.pressed ? "#26E0FF" : "#FF3DAE"
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width * 0.3
        height: width
        radius: width / 2
        color: "#FFFFFF"
    }
}
''',
    switch=dict(off='"#1C1233"', on_a='"#FF3DAE"', on_b='"#26E0FF"', overshoot='1.6',
                track_extra='''
    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: height / 2
        color: "transparent"
        border.width: 3
        border.color: "#FF3DAE"
        opacity: root.on ? 0.3 : 0
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }'''),
    checkbox=dict(radius='4', on_a='"#FF3DAE"', on_b='"#B33DFF"', tick='"#FFFFFF"'),
    button=dict(primary_border_width='1', primary_border_color='"#80FFFFFF"', sheen_color='#77FFFFFF'),
    popup=dict(shadow_color='"#FF3DAE"', shadow_dark=0.05),
    header_extra='''
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#FF3DAE" }
            GradientStop { position: 1.0; color: "#26E0FF" }
        }
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 8
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00FF3DAE" }
            GradientStop { position: 1.0; color: "#22FF3DAE" }
        }
    }''',
)

# =================================================================================================
# 8. Chroma: RGB gaming. Colours that cycle through the rainbow on the start screen, the
#    progress bar and (only while you touch them) the buttons.
# =================================================================================================
theme(
    id='dafin-premium-qml-chroma', label='Chroma RGB', group='Gaming & Neon', variant='dark',
    palette=dict(hue=230, sat=0.10, primary='#00E5A0', end='#7C4DFF', levels=(0.030, 0.060, 0.092)),
    radius=dict(xs=3, sm=6, md=10, lg=14, pill=999),
    what='colour that cycles through the rainbow, like a lit keyboard',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    property real hue: 0
    clip: true
    color: "#07080B"

    NumberAnimation on hue {
        running: root.animated
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 8000
    }

    // A wave of colour that rolls across the bottom, like a lit keyboard.
    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.height * 0.08
        anchors.leftMargin: root.width * 0.06
        spacing: 6
        Repeater {
            model: Math.max(1, Math.floor(root.width * 0.88 / 34))
            delegate: Rectangle {
                required property int index
                width: 28
                height: 28
                radius: 5
                color: Qt.hsla((root.hue + index * 0.03) % 1, 0.9, 0.55, 1)
                opacity: 0.85
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 3
                    radius: 3
                    color: "#0C0E12"
                    opacity: 0.85
                }
            }
        }
    }

    // A ring of colour, slowly turning.
    Item {
        id: halo
        width: Math.min(root.width, root.height) * 0.6
        height: width
        x: (root.width - width) / 2
        y: root.height * 0.38 - height / 2
        Repeater {
            model: 36
            delegate: Rectangle {
                required property int index
                width: 6
                height: halo.height * 0.1
                radius: 3
                x: halo.width / 2 - width / 2
                y: 0
                transformOrigin: Item.Bottom
                transform: Rotation { origin.x: 3; origin.y: halo.height / 2; angle: index * 10 }
                color: Qt.hsla((root.hue + index / 36) % 1, 0.9, 0.58, 1)
                opacity: 0.75
            }
        }
        RotationAnimation on rotation {
            running: root.animated
            loops: Animation.Infinite
            from: 0
            to: 360
            duration: 30000
        }
    }

    // Glow under the ring.
    Rectangle {
        width: halo.width * 0.6
        height: width
        radius: width / 2
        x: (root.width - width) / 2
        y: halo.y + (halo.height - height) / 2
        color: Qt.hsla(root.hue, 0.9, 0.5, 1)
        opacity: 0.08
    }
}
''',
    progress_full='''Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250
    property real hue: 0

    radius: height / 2
    color: "#15181E"
    clip: true

    NumberAnimation on hue {
        running: root.animated
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 3000
    }

    // The fill cycles through the rainbow.
    Rectangle {
        id: fill
        visible: !root.indeterminate
        width: root.width * root.fraction
        height: parent.height
        radius: root.radius
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.hsla(root.hue, 0.9, 0.55, 1) }
            GradientStop { position: 0.5; color: Qt.hsla((root.hue + 0.18) % 1, 0.9, 0.55, 1) }
            GradientStop { position: 1.0; color: Qt.hsla((root.hue + 0.36) % 1, 0.9, 0.55, 1) }
        }
        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }
    }

    Rectangle {
        id: sweep
        visible: root.indeterminate
        width: Math.max(root.height * 4, root.width * 0.3)
        height: parent.height
        radius: root.radius
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.hsla(root.hue, 0.9, 0.55, 1) }
            GradientStop { position: 1.0; color: Qt.hsla((root.hue + 0.3) % 1, 0.9, 0.55, 1) }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1000; easing.type: Easing.InOutSine }
        }
    }
}
''',
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))
    readonly property bool cycling: Theme.durationFast > 0 && (root.pressed || root.hovered) && root.visible
    property real hue: 0.45

    // The ring cycles through the colours while the handle is touched.
    NumberAnimation on hue {
        running: root.cycling
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 1600
    }

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Qt.hsla(root.hue, 0.9, 0.55, 1)
        opacity: root.pressed ? 0.3 : (root.hovered ? 0.18 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#0C0E12"
        border.width: 2
        border.color: root.cycling ? Qt.hsla(root.hue, 0.9, 0.58, 1) : Theme.primary
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width * 0.34
        height: width
        radius: width / 2
        color: "#FFFFFF"
    }
}
''',
    switch=dict(off='"#15181E"', on_a='"#00E5A0"', on_b='"#7C4DFF"', overshoot='1.6'),
    checkbox=dict(radius='3', on_a='"#00E5A0"', on_b='"#7C4DFF"', tick='"#06120D"'),
    button_extra='''
    // While the pointer is on the button, its edge runs through the rainbow.
    Rectangle {
        id: rgbEdge
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.width: 2
        visible: root.hovered && root.enabledState
        property real hue: 0
        border.color: Qt.hsla(rgbEdge.hue, 0.9, 0.58, 1)
        NumberAnimation on hue {
            running: rgbEdge.visible && Theme.durationFast > 0
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 1500
        }
    }''',
    button=dict(sheen='false'),
    header_extra='''
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#FF3B5C" }
            GradientStop { position: 0.2; color: "#FFB020" }
            GradientStop { position: 0.4; color: "#00E5A0" }
            GradientStop { position: 0.6; color: "#00B3FF" }
            GradientStop { position: 0.8; color: "#7C4DFF" }
            GradientStop { position: 1.0; color: "#FF3BD4" }
        }
        opacity: 0.85
    }''',
)

# =================================================================================================
# 9. Zen Garden: calm, light sage. Ripples spread from a stone on raked sand; a pebble handle.
# =================================================================================================
theme(
    id='dafin-premium-qml-zen-garden', label='Zen Garden', group='Calm', variant='light',
    palette=dict(hue=95, sat=0.12, primary='#4F7F5B', end='#94A97E', page=0.950, ink='#1F2A22'),
    palette_extra=dict(panelBackground='#FCFCF9', raisedBackground='#FFFFFD'),
    radius=dict(xs=6, sm=10, md=14, lg=18, pill=999),
    what='raked sand, slow ripples and river pebbles',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property real cx: root.width * 0.68
    readonly property real cy: root.height * 0.58
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F7F7F2" }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // Raked sand: long, faint, gently curving lines.
    Repeater {
        model: Math.ceil(root.height / 16)
        delegate: Rectangle {
            required property int index
            x: -20
            y: index * 16
            width: root.width + 40
            height: 1
            color: "#14324A2A"
        }
    }

    // Ripples that open out from the stone and fade, one after another.
    Repeater {
        model: 4
        delegate: Rectangle {
            id: ring
            required property int index
            property real grow: 0
            width: 60 + ring.grow * Math.min(root.width, root.height) * 0.9
            height: width * 0.62
            radius: height / 2
            x: root.cx - width / 2
            y: root.cy - height / 2
            color: "transparent"
            border.width: 1.5
            border.color: "#4F7F5B"
            opacity: 0.45 * (1 - ring.grow)
            SequentialAnimation on grow {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: ring.index * 2000 }
                NumberAnimation { from: 0; to: 1; duration: 8000; easing.type: Easing.OutSine }
            }
        }
    }

    // The stone.
    Rectangle {
        width: 74
        height: 46
        radius: height / 2
        x: root.cx - width / 2
        y: root.cy - height / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#9DA596" }
            GradientStop { position: 1.0; color: "#6E7867" }
        }
        Rectangle {
            width: parent.width * 0.4
            height: parent.height * 0.25
            radius: height / 2
            x: parent.width * 0.18
            y: parent.height * 0.18
            color: "#33FFFFFF"
        }
    }

    // A leaf that drifts across now and then.
    Rectangle {
        id: leaf
        width: 16
        height: 8
        radius: 4
        color: "#86A86E"
        property real travel: 0
        x: -30 + leaf.travel * (root.width + 60)
        y: root.height * 0.25 + Math.sin(leaf.travel * 12) * 18
        rotation: leaf.travel * 540
        SequentialAnimation on travel {
            running: root.animated
            loops: Animation.Infinite
            PauseAnimation { duration: 3000 }
            NumberAnimation { from: 0; to: 1; duration: 16000; easing.type: Easing.InOutSine }
            PauseAnimation { duration: 9000 }
        }
    }
}
''',
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: "#4F7F5B" }
            GradientStop { position: 1.0; color: "#94A97E" }''',
        fill_decor=sc.shine('#4DFFFFFF', 3200, 1500),
        end_decor='''
    // A ripple that opens from the end of the fill.
    Rectangle {
        id: endRipple
        visible: !root.indeterminate && fill.width > root.height
        property real grow: 0
        width: root.height + endRipple.grow * root.height * 2.2
        height: width
        radius: width / 2
        x: fill.width - width / 2
        y: (root.height - height) / 2
        color: "transparent"
        border.width: 1
        border.color: "#4F7F5B"
        opacity: 0.7 * (1 - endRipple.grow)
        NumberAnimation on grow {
            running: root.animated && endRipple.visible
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 2200
        }
    }''', root_clip='false', track='"#E3E6DC"', sweep_ms=1600),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A river pebble, a little wider than tall.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 8
        height: parent.height * 0.8 + 8
        radius: height / 2
        color: "#4F7F5B"
        opacity: root.pressed ? 0.22 : (root.hovered ? 0.12 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width
        height: parent.height * 0.8
        radius: height / 2
        border.width: 1
        border.color: "#5E6957"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#B3BAAA" }
            GradientStop { position: 1.0; color: "#7F8A77" }
        }
        Rectangle {
            width: parent.width * 0.42
            height: parent.height * 0.28
            radius: height / 2
            x: parent.width * 0.18
            y: parent.height * 0.16
            color: "#44FFFFFF"
        }
    }
}
''',
    switch=dict(off='"#E3E6DC"', on_a='"#4F7F5B"', on_b='"#6F9A76"', overshoot='0.8',
                knob='''        Rectangle {
            anchors.fill: parent
            radius: height / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#FFFFFF" }
                GradientStop { position: 1.0; color: "#ECEFE6" }
            }
            border.width: 1
            border.color: "#1F2A2210"
        }'''),
    checkbox=dict(radius='7', on_a='"#4F7F5B"', on_b='"#6F9A76"', tick='"#FFFFFF"'),
    button=dict(sheen='false'),
    card=dict(top=1.0, bottom=1.0, sheen=False),
    header_extra=sc.HAIRLINE,
)

# =================================================================================================
# 10. Royal Velvet: luxury, deep violet with gold. Gold dust drifts over an art deco sunburst;
#     a gem slider handle; gold sparkles in the progress bar.
# =================================================================================================
r = rnd(4.4)
theme(
    id='dafin-premium-qml-royal-velvet', label='Royal Velvet', group='Luxury', variant='dark',
    palette=dict(hue=262, sat=0.38, primary='#E8C77A', end='#B8913E', levels=(0.050, 0.085, 0.120),
                 glow='#E8C77A', focus='#E8C77A'),
    palette_extra=dict(foreground='#F5EFE2', panelForeground='#F5EFE2', mutedForeground='#B3A8C4'),
    radius=dict(xs=4, sm=8, md=12, lg=16, pill=999),
    what='deep velvet, gold hairlines, an art deco sunburst and drifting gold dust',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#1A1230" }
        GradientStop { position: 1.0; color: "#08060F" }
    }

    // The sunburst: fine gold rays from below the centre, slowly breathing.
    Item {
        id: burst
        width: Math.max(root.width, root.height) * 1.4
        height: width
        x: (root.width - width) / 2
        y: root.height * 0.95 - height / 2
        Repeater {
            model: 48
            delegate: Rectangle {
                required property int index
                width: 1
                height: burst.height / 2
                x: burst.width / 2
                y: 0
                transform: Rotation { origin.x: 0; origin.y: burst.height / 2; angle: index * 7.5 }
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00E8C77A" }
                    GradientStop { position: 1.0; color: index %% 2 === 0 ? "#40E8C77A" : "#1AE8C77A" }
                }
            }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.6; to: 1.0; duration: 5000; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.6; duration: 5000; easing.type: Easing.InOutSine }
        }
        SequentialAnimation on rotation {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -4; to: 4; duration: 24000; easing.type: Easing.InOutSine }
            NumberAnimation { from: 4; to: -4; duration: 24000; easing.type: Easing.InOutSine }
        }
    }

    // Gold dust rising and twinkling.
    Repeater {
        model: 44
        delegate: Rectangle {
            id: dust
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            readonly property real r3: %(r3)s
            property real rise: 0
            width: 1.5 + dust.r3 * 2.5
            height: width
            radius: width / 2
            color: dust.index %% 3 === 0 ? "#FFF2C9" : "#E8C77A"
            x: dust.r1 * root.width + Math.sin(dust.rise * 6 + dust.index) * 10
            y: root.height - dust.rise * root.height * (0.6 + dust.r2 * 0.5)
            opacity: (1 - dust.rise) * 0.9
            SequentialAnimation on rise {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: dust.r2 * 8000 }
                NumberAnimation { from: 0; to: 1; duration: 9000 + dust.r3 * 6000; easing.type: Easing.OutSine }
            }
        }
    }

    // A double gold frame, the deco touch.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 18
        color: "transparent"
        border.width: 1
        border.color: "#55E8C77A"
        radius: 4
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: 24
        color: "transparent"
        border.width: 1
        border.color: "#26E8C77A"
        radius: 2
    }
}
''' % r,
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: "#B8913E" }
            GradientStop { position: 0.5; color: "#F3DB9A" }
            GradientStop { position: 1.0; color: "#C9A24D" }''',
        fill_decor=sc.shine('#99FFF6D8', 1800, 300) + '''
        // Sparkles that wink on and off inside the gold.
        Repeater {
            model: 5
            delegate: Item {
                id: spark
                required property int index
                width: 6
                height: 6
                x: fill.width * ((spark.index * 0.21 + 0.08) % 1) - 3
                y: (root.height - height) / 2
                opacity: 0
                Rectangle { anchors.centerIn: parent; width: 6; height: 1.2; color: "#FFFFFF" }
                Rectangle { anchors.centerIn: parent; width: 1.2; height: 6; color: "#FFFFFF" }
                SequentialAnimation on opacity {
                    running: root.animated && fill.visible && fill.width > 12
                    loops: Animation.Infinite
                    PauseAnimation { duration: spark.index * 380 }
                    NumberAnimation { to: 1; duration: 220 }
                    NumberAnimation { to: 0; duration: 420 }
                    PauseAnimation { duration: 1400 }
                }
            }
        }''', radius='height / 2', track='"#231A38"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#E8C77A"
        opacity: root.pressed ? 0.28 : (root.hovered ? 0.15 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A cut gem: a turned square of gold with a lit facet.
    Rectangle {
        id: gem
        anchors.centerIn: parent
        width: parent.width * 0.74
        height: width
        rotation: root.pressed ? 135 : 45
        radius: 2
        border.width: 1
        border.color: "#FFF2C9"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F7E3A8" }
            GradientStop { position: 0.5; color: "#D9B45E" }
            GradientStop { position: 1.0; color: "#9C7A2E" }
        }
        Behavior on rotation {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack }
        }
        Rectangle {
            width: gem.width * 0.4
            height: width
            x: gem.width * 0.14
            y: gem.height * 0.14
            color: "#66FFFFFF"
        }
    }
}
''',
    switch=dict(off='"#231A38"', on_a='"#3A2A62"', on_b='"#4A3478"', on_border='"#E8C77A"', overshoot='1.0',
                knob='''        Rectangle {
            anchors.fill: parent
            radius: width / 2
            border.width: 1
            border.color: "#FFF2C9"
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#F7E3A8" }
                GradientStop { position: 1.0; color: "#B8913E" }
            }
        }'''),
    checkbox=dict(radius='4', on_a='"#E8C77A"', on_b='"#B8913E"', tick='"#1A1230"'),
    button=dict(sheen_color='#88FFF6D8'),
    card=dict(border_color='"#3B2E5C"', sheen=True, sheen_alpha=0.05,
              extra='''
    // A gold hairline just inside the card's top edge.
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.radius
        anchors.rightMargin: root.radius
        height: 1
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00E8C77A" }
            GradientStop { position: 0.5; color: "#80E8C77A" }
            GradientStop { position: 1.0; color: "#00E8C77A" }
        }
    }'''),
    popup=dict(border_color='"#5AE8C77A"'),
    dialog=dict(border_color='"#5AE8C77A"'),
    header_extra='''
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00E8C77A" }
            GradientStop { position: 0.5; color: "#E8C77A" }
            GradientStop { position: 1.0; color: "#00E8C77A" }
        }
    }''',
)

# =================================================================================================
# 11. Lo-fi Nights: cozy, for late study and streaming. Rain on a window with city lights; the
#     progress bar is a little equaliser; a spinning vinyl handle.
# =================================================================================================
r = rnd(6.6)
theme(
    id='dafin-premium-qml-lofi-nights', label='Lo-fi Nights', group='Cute & Cozy', variant='dark',
    palette=dict(hue=236, sat=0.32, primary='#FFB38A', end='#B5A3FF', levels=(0.055, 0.090, 0.130)),
    radius=dict(xs=6, sm=10, md=14, lg=18, pill=999),
    what='rain on the window, city lights, a little equaliser and spinning vinyl',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#14183A" }
        GradientStop { position: 0.7; color: "#1E1A3E" }
        GradientStop { position: 1.0; color: "#2B1F44" }
    }

    // City lights, softly out of focus, some of them blinking.
    Repeater {
        model: 30
        delegate: Rectangle {
            id: light
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            readonly property real r3: %(r3)s
            width: 18 + light.r3 * 40
            height: width
            radius: width / 2
            x: light.r1 * root.width - width / 2
            y: root.height * (0.55 + light.r2 * 0.4) - height / 2
            color: light.index %% 3 === 0 ? "#FFB38A" : (light.index %% 3 === 1 ? "#B5A3FF" : "#7FD3FF")
            opacity: 0.12 + light.r2 * 0.12
            SequentialAnimation on opacity {
                running: root.animated && light.index %% 4 === 0
                loops: Animation.Infinite
                NumberAnimation { to: 0.05; duration: 1800 + light.r1 * 2000; easing.type: Easing.InOutSine }
                NumberAnimation { to: 0.24; duration: 1800 + light.r1 * 2000; easing.type: Easing.InOutSine }
            }
        }
    }

    // Rain streaks running down the glass.
    Repeater {
        model: 70
        delegate: Rectangle {
            id: drop
            required property int index
            readonly property real r1: %(r1)s
            readonly property real r2: %(r2)s
            property real fall: 0
            width: 1
            height: 14 + drop.r2 * 22
            x: drop.r1 * root.width
            y: -height + drop.fall * (root.height + height * 2)
            rotation: 8
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00C9D6FF" }
                GradientStop { position: 1.0; color: "#66C9D6FF" }
            }
            SequentialAnimation on fall {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: drop.r2 * 1600 }
                NumberAnimation { from: 0; to: 1; duration: 900 + drop.r1 * 700; easing.type: Easing.InQuad }
            }
        }
    }

    // The window frame: a dark cross of muntins.
    Rectangle {
        x: root.width * 0.5 - 3
        width: 6
        height: root.height
        color: "#0D1024"
        opacity: 0.8
    }
    Rectangle {
        y: root.height * 0.42 - 3
        height: 6
        width: root.width
        color: "#0D1024"
        opacity: 0.8
    }
}
''' % r,
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: "#FFB38A" }
            GradientStop { position: 1.0; color: "#B5A3FF" }''',
        fill_decor='''
        // A little equaliser bouncing inside the fill.
        Row {
            anchors.verticalCenter: parent.verticalCenter
            x: 3
            spacing: 3
            Repeater {
                model: Math.max(0, Math.floor((root.width - 6) / 5))
                delegate: Rectangle {
                    id: bar
                    required property int index
                    property real level: 0.4
                    width: 2
                    height: Math.max(1, root.height * bar.level)
                    anchors.verticalCenter: parent.verticalCenter
                    radius: 1
                    color: "#55FFFFFF"
                    SequentialAnimation on level {
                        running: root.animated && fill.visible
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.2 + ((bar.index * 37) % 7) / 10; duration: 260 + (bar.index * 53) % 240 }
                        NumberAnimation { to: 0.9; duration: 220 + (bar.index * 29) % 200 }
                        NumberAnimation { to: 0.35; duration: 300 + (bar.index * 41) % 260 }
                    }
                }
            }
        }''', track='"#232848"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#FFB38A"
        opacity: root.pressed ? 0.25 : (root.hovered ? 0.14 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A vinyl record that spins while it is held.
    Rectangle {
        id: vinyl
        anchors.fill: parent
        radius: width / 2
        color: "#15151C"
        border.width: 1
        border.color: root.hovered || root.pressed ? "#FFB38A" : "#3A3A48"
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.72
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: "#2C2C38"
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.4
            height: width
            radius: width / 2
            color: "#FFB38A"
            Rectangle {
                width: parent.width * 0.5
                height: 1.5
                x: parent.width * 0.5
                y: parent.height / 2
                color: "#B5A3FF"
            }
        }
        RotationAnimation on rotation {
            running: root.pressed && Theme.durationFast > 0
            loops: Animation.Infinite
            from: 0
            to: 360
            duration: 1400
        }
    }
}
''',
    switch=dict(off='"#232848"', on_a='"#FFB38A"', on_b='"#B5A3FF"', overshoot='1.6'),
    checkbox=dict(radius='6', on_a='"#FFB38A"', on_b='"#B5A3FF"', tick='"#1A1530"'),
    header_extra=sc.HAIRLINE,
)

# =================================================================================================
# 12. Ocean Breeze: fresh and light, for travel and everyday videos. Waves roll along the start
#     screen; a wave crest runs through the progress bar; a pearl handle.
# =================================================================================================
theme(
    id='dafin-premium-qml-ocean-breeze', label='Ocean Breeze', group='Calm', variant='light',
    palette=dict(hue=198, sat=0.45, primary='#1290D0', end='#21BDB0', page=0.958),
    radius=dict(xs=6, sm=10, md=14, lg=20, pill=999),
    what='rolling waves, sea glass and a pearl handle',
    start='''Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F4FBFF" }
        GradientStop { position: 0.6; color: "#E6F5FB" }
        GradientStop { position: 1.0; color: "#D3EEF5" }
    }

    // The sun's glint on the water.
    Rectangle {
        width: Math.min(root.width, root.height) * 0.5
        height: width
        radius: width / 2
        x: root.width * 0.72 - width / 2
        y: root.height * 0.12
        color: "#FFF5D6"
        opacity: 0.6
    }

    // Layers of waves, each a row of wide crests sliding along at its own pace.
    Repeater {
        model: 4
        delegate: Item {
            id: layer
            required property int index
            readonly property real crest: 220 + layer.index * 40
            readonly property color tone: layer.index === 0 ? "#BFE6F3" : (layer.index === 1 ? "#93D3EA"
                                         : (layer.index === 2 ? "#5CB9DA" : "#2A9CC8"))
            property real slide: 0
            width: root.width + layer.crest * 2
            height: root.height * (0.42 - layer.index * 0.07)
            x: (layer.index % 2 === 0 ? -layer.slide : layer.slide - layer.crest)
            y: root.height - height + Math.sin(layer.slide / layer.crest * 6.283) * 4
            Repeater {
                model: Math.ceil(layer.width / layer.crest) + 1
                delegate: Rectangle {
                    required property int index
                    x: index * layer.crest - layer.crest * 0.1
                    y: 0
                    width: layer.crest * 1.2
                    height: layer.height * 0.5
                    radius: height / 2
                    color: layer.tone
                }
            }
            Rectangle {
                y: layer.height * 0.25
                width: layer.width
                height: layer.height * 0.75
                color: layer.tone
            }
            NumberAnimation on slide {
                running: root.animated
                loops: Animation.Infinite
                from: 0
                to: layer.crest
                duration: 7000 - layer.index * 1200
            }
        }
    }

    // Gulls, two small arcs gliding by.
    Item {
        id: gull
        property real glide: 0
        x: -40 + gull.glide * (root.width + 80)
        y: root.height * 0.2 + Math.sin(gull.glide * 9) * 10
        width: 22
        height: 8
        Rectangle { x: 0; y: 2; width: 11; height: 2; radius: 1; rotation: 20; color: "#4A6E80" }
        Rectangle { x: 10; y: 2; width: 11; height: 2; radius: 1; rotation: -20; color: "#4A6E80" }
        SequentialAnimation on glide {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0; to: 1; duration: 20000; easing.type: Easing.Linear }
            PauseAnimation { duration: 6000 }
        }
    }
}
''',
    progress_decor=dict(
        stops='''            GradientStop { position: 0.0; color: "#1290D0" }
            GradientStop { position: 1.0; color: "#21BDB0" }''',
        fill_decor='''
        // A wave crest running along the fill.
        Item {
            id: crests
            width: root.width + 16
            height: parent.height
            Repeater {
                model: Math.ceil(crests.width / 16) + 1
                delegate: Rectangle {
                    required property int index
                    x: index * 16
                    y: -crests.height * 0.55
                    width: 16
                    height: crests.height
                    radius: height / 2
                    color: "#40FFFFFF"
                }
            }
            NumberAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                from: -16
                to: 0
                duration: 900
            }
        }''', track='"#D8EBF2"'),
    handle='''Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#1290D0"
        opacity: root.pressed ? 0.24 : (root.hovered ? 0.12 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A pearl: white to sea blue with a bright glint.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        border.width: 1
        border.color: root.hovered || root.pressed ? "#1290D0" : "#9CC9DB"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#FFFFFF" }
            GradientStop { position: 1.0; color: "#CFEAF5" }
        }
        Rectangle {
            width: parent.width * 0.32
            height: width
            radius: width / 2
            x: parent.width * 0.2
            y: parent.height * 0.16
            color: "#FFFFFF"
        }
    }
}
''',
    switch=dict(off='"#D8EBF2"', on_a='"#1290D0"', on_b='"#21BDB0"', overshoot='1.4'),
    checkbox=dict(radius='6', on_a='"#1290D0"', on_b='"#21BDB0"', tick='"#FFFFFF"'),
    card=dict(top=1.0, bottom=1.0, sheen=False),
    header_extra=sc.HAIRLINE,
)


# =================================================================================================


def write(folder, name, text):
    path = os.path.join(BUNDLED, folder, 'qml')
    os.makedirs(path, exist_ok=True)
    with open(os.path.join(path, name + '.qml'), 'w') as f:
        f.write(text)


def build(t):
    label = t['label']
    folder = t['id']
    spec = dict(t['palette'], id=folder, label=label)
    if t['variant'] == 'dark':
        pal = dark_palette(spec)
        base = 'dafin-premium'
    else:
        pal = light_palette(spec)
        base = 'dafin-premium-light'
    pal.update(t.get('palette_extra', {}))
    doc = {
        'name': folder, 'schemaVersion': 1, 'extends': base, 'variant': t['variant'], 'label': label,
        'palette': pal,
        'semantic': {'focusRing': spec.get('focus', pal['exportGlow'])},
        'metrics': {'radius': t['radius']},
    }
    os.makedirs(os.path.join(BUNDLED, folder), exist_ok=True)
    with open(os.path.join(BUNDLED, folder, 'theme.json'), 'w') as f:
        json.dump(doc, f, indent=2)
        f.write('\n')

    head = sc.HEADER.replace('{{LABEL}}', label)
    card = t.get('card', {})
    panel_card = dict(card)
    panel_card.setdefault('border_color', 'control && control.border ? control.border.color : Theme.panelBorder')
    panel_card['border_width'] = 'control && control.border ? control.border.width : 1'
    assets_card = dict(card)
    assets_card['border_width'] = 'Theme.c.assetsPanel.borderWidth'
    write(folder, 'PanelFrameBackground', sc.card(label, 'a panel card', sc.RADIUS_PANEL, **panel_card))
    write(folder, 'AssetsPanelBackground', sc.card(label, 'the media and effects panel', sc.RADIUS_ASSETS, **assets_card))
    write(folder, 'PropertiesPanelBackground',
          sc.card(label, 'the properties panel (clear on a phone, where it is a sheet)', sc.RADIUS_NONE,
                  border_width='0', sheet=True, **{k: v for k, v in card.items() if k not in ('extra', 'border_width')}))
    write(folder, 'EditorHeaderBackground',
          sc.strip(label, 'the header under the title bar', top=1.0, bottom=1.18, light_bottom=1.025,
                   extra=t.get('header_extra', sc.HAIRLINE)))
    write(folder, 'TimelineToolbarBackground', sc.strip(label, 'the timeline toolbar'))
    write(folder, 'PreviewTransportBarBackground', sc.strip(label, 'the strip under the preview'))
    pop = t.get('popup', {})
    rad_menu = 'Theme.c.themedContextMenu.radius'
    rad_combo = 'Theme.c.themedComboBox.popupRadius'
    write(folder, 'ThemedContextMenuBackground', sc.popup(label, 'menus, rounded cards with a soft shadow', rad_menu, **pop))
    write(folder, 'ThemedComboBoxPopupBackground', sc.popup(label, 'the list of a combo box', rad_combo, **pop))
    write(folder, 'ThemedDialogBackground', sc.dialog(label, **t.get('dialog', {})))
    write(folder, 'ThemedToolTipBackground', sc.tooltip(label, border_color=pop.get('border_color', 'Theme.panelBorder')))
    write(folder, 'ThemedMenuItemBackground', sc.menu_item(label))
    btn = dict(t.get('button', {}))
    if 'button_extra' in t:
        btn['extra'] = t['button_extra']
    write(folder, 'ThemedButtonBackground', sc.button(label, **btn))
    write(folder, 'ThemedSliderTrack', sc.slider_track(label, **t.get('slider', {})))
    write(folder, 'ThemedSwitchIndicator', sc.switch(label, **t.get('switch', {})))
    write(folder, 'ThemedCheckBoxIndicator', sc.checkbox(label, **t.get('checkbox', {})))
    write(folder, 'ThemedSliderHandle', head.replace('{{WHAT}}', 'the slider handle') + t['handle'])
    write(folder, 'StartScreenBackground',
          head.replace('{{WHAT}}', 'the start screen, ' + t['what'] + '. Motion stops with Reduce motion on')
          + t['start'])
    if 'progress_full' in t:
        write(folder, 'ThemedProgressBarBackground',
              head.replace('{{WHAT}}', 'the progress bar. Motion stops with Reduce motion on') + t['progress_full'])
    else:
        write(folder, 'ThemedProgressBarBackground', sc.progress(label, 'the progress bar', **t['progress_decor']))
    return dict(id=folder, label=label, group=t['group'], variant=t['variant'])


def main():
    entries = [build(t) for t in THEMES]
    print(len(entries), 'Premium QML themes written; catalog.json lists them (edit it by hand for a new one).')


if __name__ == '__main__':
    main()
