"""Shared QML slot templates for the Dafin Premium QML themes.

Placeholders are written {{NAME}} and filled per theme. Every file is visual only: no input
handlers except the dialog's click guard (which the standard dialog background has too), no
network, no files. Motion stops with Reduce motion on (animation durations 0).
"""

HEADER = '''import QtQuick
import Drift

// {{LABEL}} (Dafin Premium QML theme): {{WHAT}}. Visual only: no input, network or files.
'''


def fill(template, values):
    out = template
    for key, val in values.items():
        out = out.replace('{{' + key + '}}', str(val))
    if '{{' in out:
        raise ValueError('unfilled placeholder in template: ' + out[out.index('{{'):out.index('{{') + 40])
    return out


# --- Cards: panels, assets, properties ---------------------------------------------------------

CARD = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    {{RADIUS_LINE}}
    border.width: {{BORDER_WIDTH}}
    border.color: {{BORDER_COLOR}}
    color: "transparent"
    gradient: {{GRADIENT_EXPR}}

    Gradient {
        id: cardGradient
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, {{TOP_FACTOR}}) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.02) : Qt.darker(Theme.panelBackground, {{BOTTOM_FACTOR}}) }
    }

    // A one-pixel light along the top edge, the sheen of a lit card.
    Rectangle {
        visible: {{SHEEN_VISIBLE}}
        anchors.top: parent.top
        anchors.topMargin: 1
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Math.max(2, root.radius * 0.7)
        anchors.rightMargin: Math.max(2, root.radius * 0.7)
        height: 1
        color: root.lightLook ? "#FFFFFF" : Qt.rgba(1, 1, 1, {{SHEEN_ALPHA}})
    }
{{EXTRA}}
}
'''

RADIUS_PANEL = 'radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd'
RADIUS_ASSETS = 'radius: Theme.c.assetsPanel.radius'
RADIUS_NONE = 'radius: 0'


def card(label, what, radius_line, border_color='Theme.panelBorder', border_width='1',
         top=1.08, bottom=1.1, sheen=True, sheen_alpha=0.06, extra='', sheet=False):
    gradient = 'root.sheet ? null : cardGradient' if sheet else 'cardGradient'
    text = fill(CARD, dict(LABEL=label, WHAT=what, RADIUS_LINE=radius_line, BORDER_WIDTH=border_width,
                           BORDER_COLOR=border_color, GRADIENT_EXPR=gradient, TOP_FACTOR=top,
                           BOTTOM_FACTOR=bottom, SHEEN_VISIBLE=('!root.sheet' if sheet else 'true') if sheen else 'false',
                           SHEEN_ALPHA=sheen_alpha, EXTRA=extra))
    if sheet:
        text = text.replace('    readonly property bool lightLook',
                            '    readonly property bool sheet: !!(control && control.sheetMode === true)\n'
                            '    readonly property bool lightLook', 1)
    return text


# --- Strips: header, timeline toolbar, preview transport ----------------------------------------

STRIP = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, {{TOP_FACTOR}}) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, {{LIGHT_BOTTOM}}) : Qt.darker(Theme.panelBackground, {{BOTTOM_FACTOR}}) }
    }
{{EXTRA}}
}
'''

HAIRLINE = '''
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.border
    }
'''


def strip(label, what, top=1.06, bottom=1.0, light_bottom=1.015, extra=''):
    return fill(STRIP, dict(LABEL=label, WHAT=what, TOP_FACTOR=top, BOTTOM_FACTOR=bottom,
                            LIGHT_BOTTOM=light_bottom, EXTRA=extra))


# --- Popups: context menu, combo box list, tooltip -----------------------------------------------

POPUP = HEADER + '''Item {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    readonly property real cornerRadius: {{RADIUS}}

    // Soft shadow: faint rounded layers behind the card (no effects module needed).
    Repeater {
        model: {{SHADOW_LAYERS}}
        delegate: Rectangle {
            required property int index
            readonly property real spread: (index + 1) * 3
            x: -spread
            y: -spread + 4
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.cornerRadius + spread
            color: {{SHADOW_COLOR}}
            opacity: root.lightLook ? {{SHADOW_LIGHT}} : {{SHADOW_DARK}}
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius
        border.width: 1
        border.color: {{BORDER_COLOR}}
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.raisedBackground }
            GradientStop { position: 1.0; color: root.lightLook ? Theme.raisedBackground : Theme.panelBackground }
        }
    }
{{EXTRA}}
}
'''


def popup(label, what, radius, shadow_color='"#000000"', shadow_dark=0.07, shadow_light=0.04, layers=5,
          border_color='Theme.panelBorder', extra=''):
    return fill(POPUP, dict(LABEL=label, WHAT=what, RADIUS=radius, SHADOW_COLOR=shadow_color,
                            SHADOW_DARK=shadow_dark, SHADOW_LIGHT=shadow_light, SHADOW_LAYERS=layers,
                            BORDER_COLOR=border_color, EXTRA=extra))


DIALOG = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    radius: Theme.radiusLg
    border.width: 1
    border.color: {{BORDER_COLOR}}
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.raisedBackground }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.raisedBackground, 1.03) : Qt.darker(Theme.raisedBackground, 1.45) }
    }

    // Soft shadow: a few faint rounded layers behind the card.
    Repeater {
        model: 6
        delegate: Rectangle {
            required property int index
            readonly property real spread: (index + 1) * 4
            z: -1
            x: -spread
            y: -spread + 6
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.radius + spread
            color: {{SHADOW_COLOR}}
            opacity: root.lightLook ? 0.035 : 0.06
        }
    }
{{EXTRA}}
    Accessible.role: Accessible.Dialog
    Accessible.name: control && control.title ? control.title : ""

    // The click guard of the standard dialog background: clicks on the card stay on the card.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        preventStealing: true
        onPressed: (mouse) => { mouse.accepted = true }
    }
}
'''


def dialog(label, border_color='Theme.panelBorder', shadow_color='"#000000"', extra=''):
    return fill(DIALOG, dict(LABEL=label, WHAT='dialogs and windows made inside Dafin', BORDER_COLOR=border_color,
                             SHADOW_COLOR=shadow_color, EXTRA=extra))


TOOLTIP = HEADER + '''Rectangle {
    id: root
    property var control

    radius: Theme.c.themedToolTip.radius
    color: Theme.raisedBackground
    border.width: 1
    border.color: {{BORDER_COLOR}}
{{EXTRA}}
}
'''


def tooltip(label, border_color='Theme.panelBorder', extra=''):
    return fill(TOOLTIP, dict(LABEL=label, WHAT='tooltips', BORDER_COLOR=border_color, EXTRA=extra))


MENU_ITEM = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property bool lit: !!(control && control.highlighted === true && control.enabled !== false)

    radius: Theme.c.themedMenuItem.radius
    color: root.lit ? {{LIT_COLOR}} : "transparent"

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // A short bar at the leading edge of the highlighted row.
    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: root.lit ? parent.height * 0.5 : 0
        radius: 1.5
        color: {{BAR_COLOR}}
        visible: {{BAR_VISIBLE}}
        Behavior on height {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
'''


def menu_item(label, lit='Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.14)',
              bar='Theme.primary', bar_visible='true'):
    return fill(MENU_ITEM, dict(LABEL=label, WHAT='the highlighted row of menus', LIT_COLOR=lit, BAR_COLOR=bar,
                                BAR_VISIBLE=bar_visible))


# --- Buttons -----------------------------------------------------------------------------------

BUTTON = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property string variant: control && control.variant ? control.variant : "secondary"
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool hovered: !!(control && control.hovered === true)
    readonly property bool focused: !!(control && control.visualFocus === true)
    readonly property bool enabledState: !(control && control.enabled === false)
    readonly property bool primary: variant === "primary"
    readonly property bool flat: variant === "ghost" || variant === "destructive"
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    implicitHeight: Theme.controlHeight
    radius: control && control.radius !== undefined ? control.radius : Theme.radiusSm
    clip: true
    color: {
        if (root.primary)
            return "transparent"
        if (root.flat)
            return root.pressed ? Theme.panelMuted : (root.hovered && root.enabledState ? Theme.popoverHover : "transparent")
        if (!root.enabledState)
            return Theme.raisedBackground
        if (root.lightLook)
            return root.pressed ? Theme.panelMuted : (root.hovered ? Theme.popoverHover : Theme.raisedBackground)
        return root.pressed ? Theme.panelMuted : (root.hovered ? Qt.lighter(Theme.panelMuted, 1.1) : Qt.darker(Theme.panelMuted, 1.1))
    }
    border.width: root.focused ? 2 : (root.primary || root.flat ? {{PRIMARY_BORDER_WIDTH}} : 1)
    border.color: root.focused ? Theme.c.themedButton.focusBorder
                               : (root.primary ? {{PRIMARY_BORDER_COLOR}}
                                               : (root.lightLook ? Theme.panelBorder : Qt.lighter(Theme.panelMuted, 1.15)))
    opacity: root.enabledState ? 1 : 0.6

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // The fill of the primary button.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.primary
        opacity: !root.enabledState ? 0.5 : (root.pressed ? 0.75 : (root.hovered ? 0.92 : 1))
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: {{FILL_A}} }
            GradientStop { position: 1.0; color: {{FILL_B}} }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A light that crosses the primary button once each time the pointer comes onto it.
    Rectangle {
        id: sheen
        visible: root.primary && {{SHEEN}}
        width: root.height * 1.6
        height: root.height
        y: 0
        x: root.hovered ? root.width + width : -width * 1.5
        rotation: 0
        opacity: 0.9
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 0.5; color: "{{SHEEN_COLOR}}" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
        Behavior on x {
            enabled: root.hovered && Theme.durationFast > 0
            NumberAnimation { duration: 650; easing.type: Easing.OutCubic }
        }
    }
{{EXTRA}}
}
'''


def button(label, fill_a='Theme.exportGradientTop', fill_b='Theme.exportGradientBottom', sheen='true',
           sheen_color='#55FFFFFF', primary_border_width='0', primary_border_color='"transparent"', extra=''):
    return fill(BUTTON, dict(LABEL=label, WHAT='buttons', FILL_A=fill_a, FILL_B=fill_b, SHEEN=sheen,
                             SHEEN_COLOR=sheen_color, PRIMARY_BORDER_WIDTH=primary_border_width,
                             PRIMARY_BORDER_COLOR=primary_border_color, EXTRA=extra))


# --- Slider track --------------------------------------------------------------------------------

SLIDER_TRACK = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property real position: control ? Math.max(0, Math.min(1, control.visualPosition)) : 0
    readonly property bool dragging: !!(control && control.pressed === true)

    radius: {{RADIUS}}
    color: Theme.sliderTrack

    Rectangle {
        width: Math.max(root.height, root.position * root.width)
        height: parent.height
        radius: parent.radius
        visible: root.position > 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: {{FILL_A}} }
            GradientStop { position: 1.0; color: {{FILL_B}} }
        }
        // Follows programmatic changes smoothly, but never trails a drag.
        Behavior on width {
            enabled: !root.dragging && !EditorState.previewDragActive
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
    }
{{EXTRA}}
}
'''


def slider_track(label, radius='height / 2', fill_a='Theme.primary', fill_b='Theme.exportGlow', extra=''):
    return fill(SLIDER_TRACK, dict(LABEL=label, WHAT='the slider track, filled up to the handle', RADIUS=radius,
                                   FILL_A=fill_a, FILL_B=fill_b, EXTRA=extra))


# --- Switch --------------------------------------------------------------------------------------

SWITCH = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: {{RADIUS}}
    color: {{OFF_COLOR}}
    border.width: 1
    border.color: root.on ? {{ON_BORDER}} : (root.lightLook ? Theme.panelBorder : Theme.scrollbarHandle)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: {{ON_A}} }
            GradientStop { position: 1.0; color: {{ON_B}} }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
{{TRACK_EXTRA}}
    Item {
        id: knob
        x: root.on ? parent.width - width - 3 : 3
        y: 3
        width: parent.height - 6
        height: width
        scale: root.pressed ? 0.88 : 1.0
        Behavior on x {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: {{OVERSHOOT}} }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
{{KNOB}}
    }
}
'''

KNOB_PLAIN = '''        Rectangle {
            anchors.fill: parent
            radius: {{KNOB_RADIUS}}
            color: "#FFFFFF"
            border.width: root.lightLook ? 1 : 0
            border.color: Qt.rgba(0, 0, 0, 0.08)
        }'''


def switch(label, knob=None, radius='height / 2', off='Theme.panelMuted', on_a='Theme.exportGradientTop',
           on_b='Theme.exportGradientBottom', on_border='"transparent"', overshoot='1.4', track_extra='',
           knob_radius='width / 2'):
    knob_qml = knob if knob is not None else fill(KNOB_PLAIN, dict(KNOB_RADIUS=knob_radius))
    return fill(SWITCH, dict(LABEL=label, WHAT='switches; the knob glides across with a small spring',
                             RADIUS=radius, OFF_COLOR=off, ON_A=on_a, ON_B=on_b, ON_BORDER=on_border,
                             OVERSHOOT=overshoot, TRACK_EXTRA=track_extra, KNOB=knob_qml))


# --- Check box -----------------------------------------------------------------------------------

CHECKBOX = HEADER + '''Rectangle {
    id: root
    property var control

    readonly property bool checked: !!(control && control.checked === true)
    readonly property bool hovered: !!(control && control.hovered === true)
    readonly property bool focused: !!(control && control.visualFocus === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: {{RADIUS}}
    color: root.checked ? "transparent" : (root.hovered ? Theme.popoverHover : (root.lightLook ? "#FFFFFF" : Theme.panelBackground))
    border.width: root.checked ? 0 : 1
    border.color: root.hovered ? Theme.mutedForeground : Theme.panelBorder
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        id: fillBox
        anchors.fill: parent
        radius: parent.radius
        opacity: root.checked ? 1 : 0
        scale: root.checked ? 1 : 0.6
        gradient: Gradient {
            GradientStop { position: 0.0; color: {{ON_A}} }
            GradientStop { position: 1.0; color: {{ON_B}} }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 2.2 }
        }
    }

    // The tick: a short and a long stroke, drawn in after the box fills.
    Item {
        id: tick
        anchors.centerIn: parent
        width: parent.width * 0.62
        height: parent.height * 0.62
        rotation: -45
        opacity: root.checked ? 1 : 0
        scale: root.checked ? 1 : 0.4
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 2.5 }
        }
        Rectangle {
            x: tick.width * 0.12
            y: tick.height * 0.22
            width: Math.max(2, tick.width * 0.16)
            height: tick.height * 0.42
            radius: width / 2
            color: {{TICK_COLOR}}
        }
        Rectangle {
            x: tick.width * 0.12
            y: tick.height * 0.22 + tick.height * 0.42 - height
            width: tick.width * 0.82
            height: Math.max(2, tick.width * 0.16)
            radius: height / 2
            color: {{TICK_COLOR}}
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: root.radius + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
        visible: root.focused
    }
}
'''


def checkbox(label, radius='4', on_a='Theme.exportGradientTop', on_b='Theme.exportGradientBottom',
             tick='Theme.primaryForeground'):
    return fill(CHECKBOX, dict(LABEL=label, WHAT='check boxes; the box fills and the tick springs in',
                               RADIUS=radius, ON_A=on_a, ON_B=on_b, TICK_COLOR=tick))


# --- Progress bar --------------------------------------------------------------------------------

PROGRESS = HEADER + '''// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: {{RADIUS}}
    color: {{TRACK_COLOR}}
    clip: {{ROOT_CLIP}}
{{TRACK_EXTRA}}
    Rectangle {
        id: fill
        visible: !root.indeterminate
        width: root.width * root.fraction
        height: parent.height
        radius: root.radius
        clip: true
        gradient: Gradient {
            orientation: Gradient.Horizontal
{{FILL_STOPS}}
        }

        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }
{{FILL_DECOR}}
    }
{{END_DECOR}}
    // Unknown length: a short segment glides along the track.
    Rectangle {
        id: sweep
        visible: root.indeterminate
        width: Math.max(root.height * 4, root.width * 0.3)
        height: parent.height
        radius: root.radius
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
{{FILL_STOPS}}
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: {{SWEEP_MS}}; easing.type: Easing.InOutSine }
        }
    }
}
'''

STOPS_PRIMARY = '''            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.exportGlow }'''

SHINE = '''
        // A soft light that sweeps across the fill.
        Rectangle {
            id: shine
            width: Math.max(root.height * 4, fill.width * 0.45)
            height: parent.height
            x: -width
            visible: fill.width > 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#00FFFFFF" }
                GradientStop { position: 0.5; color: "{{SHINE_COLOR}}" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation { from: -shine.width; to: fill.width; duration: {{SHINE_MS}}; easing.type: Easing.InOutSine }
                PauseAnimation { duration: {{SHINE_PAUSE}} }
            }
        }'''


def shine(color='#66FFFFFF', ms=1800, pause=250):
    return fill(SHINE, dict(SHINE_COLOR=color, SHINE_MS=ms, SHINE_PAUSE=pause))


def progress(label, what, track='Theme.border', stops=STOPS_PRIMARY, fill_decor='', end_decor='',
             track_extra='', radius='height / 2', root_clip='true', sweep_ms=1100):
    return fill(PROGRESS, dict(LABEL=label, WHAT=what, TRACK_COLOR=track, FILL_STOPS=stops,
                               FILL_DECOR=fill_decor, END_DECOR=end_decor, TRACK_EXTRA=track_extra,
                               RADIUS=radius, ROOT_CLIP=root_clip, SWEEP_MS=sweep_ms))


def handle(label, what, body):
    return HEADER.replace('{{LABEL}}', label).replace('{{WHAT}}', what) + body
