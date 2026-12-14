#!/usr/bin/env python3
"""Writes Dafin's Filmora-style text animation presets (dafin-anim-*.json) into presets/text-animations/.

Run from the repository root: python3 scripts/gen-dafin-text-animations.py presets/text-animations
Each preset names its gallery chips in "gallery" (see textAnimationGalleryGroups)."""
import json
import os
import sys

OUT = sys.argv[1]
order = [600]


def stagger(**over):
    sel = {"driver": "stagger", "domain": "{unit}", "order": "{order}",
           "staggerUs": {"$": "stagger", "mul": 1000000},
           "durationUs": {"$": "duration", "mul": 1000000}, "ease": "{ease}"}
    sel.update(over)
    return sel


def wiggle(domain, wave="sine", hz="{speed}", phase=34.4, lo=-100, hi=100, mode=None):
    s = {"driver": "wiggle", "domain": domain, "wave": wave, "frequencyHz": hz,
         "spatialPhaseDeg": phase, "minAmount": lo, "maxAmount": hi}
    if mode:
        s["mode"] = mode
    return s


def p_scalar(pid, label, unit, lo, hi, step, default):
    return {"id": pid, "type": "scalar", "label": label, "unit": unit, "min": lo, "max": hi,
            "step": step, "default": default}


def p_color(pid, label, default):
    return {"id": pid, "type": "color", "label": label, "default": default}


def p_bool(pid, label, default):
    return {"id": pid, "type": "bool", "label": label, "default": default}


SPEED = p_scalar("speed", "Speed", "Hz", 0.1, 8, 0.1, 1.0)

written = []


def preset(name, label, gallery, animators, *, slots=("in", "out"), defaults=None, params=None,
           flags=None, caret=None, sample=None, category="kinetic"):
    order[0] += 2
    d = {
        "format": 1,
        "id": "dafin.anim." + name,
        "label": label,
        "category": category,
        "gallery": gallery,
        "sampleText": sample or label,
        "slots": list(slots),
        "order": order[0],
    }
    if defaults:
        d["defaults"] = defaults
    if flags:
        d["flags"] = flags
    if params:
        d["params"] = params
    d["animators"] = animators
    if caret:
        d["caret"] = caret
    path = os.path.join(OUT, "dafin-anim-" + name + ".json")
    with open(path, "w", encoding="utf-8") as f:
        f.write(json.dumps(d, indent=2, ensure_ascii=False) + "\n")
    written.append((d["id"], label, gallery, slots))


def reveal(props, extra=None):
    """One stagger animator over the common params, `props` at full coverage."""
    a = [{"selectors": ["stagger"], "props": props}]
    return a + (extra or [])


def ch(stag=0.04, dur=0.5, ease="easeOut", order_="forward", unit="character"):
    return {"unit": unit, "stagger": stag, "duration": dur, "ease": ease, "order": order_}


BLUR = p_scalar("blur", "Blur strength", "px", 0, 48, 1, 24)

# ----- Typing ------------------------------------------------------------------------------------
CARET_PARAMS = [
    p_bool("caret", "Caret", True),
    p_scalar("lead", "Caret lead", "s", 0, 2, 0.05, 0.3),
    p_scalar("hold", "Hold after", "s", 0, 5, 0.1, 0.6),
    p_bool("collapse", "Re-centre as it types", False),
]


def typing(name, label, gallery, *, unit="character", stag=0.07, shape="bar", collapse=False,
           caret_on=True, extra_props=None, slots=("in", "out"), order_="forward", width=0.08,
           sample=None):
    params = [dict(p) for p in CARET_PARAMS]
    params[0]["default"] = caret_on
    params[3]["default"] = collapse
    props = {"opacity": 0}
    if extra_props:
        props.update(extra_props)
    preset(name, label, gallery,
           [{"selectors": [stagger(durationUs=0)], "props": props, "collapseHidden": "{collapse}"}],
           slots=slots, defaults={"unit": unit, "stagger": stag, "order": order_},
           flags={"durationLocked": True, "mirrorForOut": False}, params=params,
           caret={"enabled": "{caret}", "shape": shape, "widthEm": width,
                  "leadUs": {"$": "lead", "mul": 1000000}, "blinkOnUs": 200000, "blinkOffUs": 300000,
                  "holdAfterUs": {"$": "hold", "mul": 1000000}},
           category="character", sample=sample or "Typing...")


typing("typing-cursor", "Typing Cursor", ["typing", "trending"])
typing("typewriter-words", "Typewriter by Word", ["typing"], unit="word", stag=0.2, sample="One word at a time")
typing("typewriter-centred", "Typewriter Centred", ["typing"], collapse=True)
typing("retro-typing", "Retro Typing", ["typing"], shape="block", width=0.55, stag=0.09, sample="> HELLO_")
typing("terminal-typing", "Terminal Typing", ["typing"], shape="underscore", width=0.55, stag=0.05)
typing("quick-type", "Quick Type", ["typing"], stag=0.03, caret_on=False)
typing("backspace", "Backspace", ["typing"], slots=("out",), order_="backward", stag=0.05)

TYPE = ["typing"]
preset("type-pop", "Type & Pop", TYPE + ["bounce"], reveal({"opacity": 0, "scale": "{from}"}),
       defaults=ch(0.06, 0.2, "back"), params=[p_scalar("from", "Start size", "%", 0, 200, 5, 40)],
       category="character")
preset("type-drop", "Type Drop", TYPE + ["move"],
       reveal({"opacity": 0, "position": {"x": 0, "y": {"$": "height", "mul": -1}, "unit": "em"}}),
       defaults=ch(0.06, 0.25, "easeOut"), params=[p_scalar("height", "Height", "em", 0, 3, 0.05, 0.6)],
       category="character")
preset("soft-typewriter", "Soft Typewriter", TYPE + ["fadeBlur", "trending"],
       reveal({"opacity": 0, "blur": "{blur}"}), defaults=ch(0.06, 0.22, "linear"),
       params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 10)], category="character")
preset("type-highlight", "Type Highlight", TYPE + ["light"],
       [{"selectors": [stagger(durationUs=0)], "props": {"opacity": 0}},
        {"selectors": [stagger(durationUs={"$": "decay", "mul": 1000000}, ease="linear")],
         "props": {"fillColor": "{color}"}}],
       defaults=ch(0.06, 0.0, "linear"), flags={"durationLocked": True, "mirrorForOut": False},
       params=[p_color("color", "Highlight colour", "#ffffd23f"),
               p_scalar("decay", "Highlight fades over", "s", 0.05, 2, 0.05, 0.4)],
       category="character")
preset("fade-type", "Fade Type", TYPE + ["fadeBlur"], reveal({"opacity": 0}),
       defaults=ch(0.05, 0.3, "smooth"), category="character")

# ----- String Blur family ------------------------------------------------------------------------
SB = ["fadeBlur"]
preset("string-blur-words", "String Blur by Word", SB, reveal({"opacity": 0, "blur": "{blur}"}),
       defaults={"unit": "word", "stagger": 0.0, "duration": 0.8, "ease": "linear"}, params=[BLUR],
       category="word", sample="String blur words")
preset("string-blur-wave", "String Blur Wave", SB + ["trending"], reveal({"opacity": 0, "blur": "{blur}"}),
       defaults=ch(0.04, 0.6, "linear"), params=[BLUR], category="character", sample="STRING BLUR")
preset("string-blur-random", "String Blur Random", SB, reveal({"opacity": 0, "blur": "{blur}"}),
       defaults=ch(0.03, 0.6, "linear", "random"), params=[BLUR], category="character", sample="STRING BLUR")
preset("string-blur-center", "String Blur Centre", SB, reveal({"opacity": 0, "blur": "{blur}"}),
       defaults=ch(0.04, 0.6, "linear", "centerOut"), params=[BLUR], category="character", sample="STRING BLUR")
preset("string-blur-rise", "String Blur Rise", SB + ["move"],
       reveal({"opacity": 0, "blur": "{blur}", "position": {"x": 0, "y": "{rise}", "unit": "em"}}),
       defaults=ch(0.03, 0.7, "smooth"),
       params=[BLUR, p_scalar("rise", "Rise", "em", 0, 3, 0.05, 0.4)], category="character", sample="STRING BLUR")
preset("string-blur-zoom", "String Blur Zoom", SB + ["zoom"],
       reveal({"opacity": 0, "blur": "{blur}", "scale": "{from}"}), defaults=ch(0.03, 0.7, "smooth"),
       params=[BLUR, p_scalar("from", "Start size", "%", 0, 300, 5, 160)], category="character",
       sample="STRING BLUR")
preset("string-blur-stretch", "String Blur Stretch", SB,
       reveal({"opacity": 0, "blur": "{blur}", "tracking": "{spread}", "trackingUnit": "em"}),
       defaults=ch(0.0, 0.9, "smooth"), params=[BLUR, p_scalar("spread", "Spread", "em", 0, 3, 0.05, 0.6)],
       category="character", sample="STRING BLUR")
preset("blur-right", "Blur Right", SB + ["move"],
       reveal({"opacity": 0, "blur": "{blur}", "position": {"x": {"$": "dist", "mul": -1}, "y": 0, "unit": "em"}}),
       defaults=ch(0.04, 0.5, "easeOut"), params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 16),
                                                  p_scalar("dist", "Distance", "em", 0, 4, 0.05, 0.8)],
       flags={"mirrorForOut": False}, category="character")
preset("blur-left", "Blur Left", SB + ["move"],
       reveal({"opacity": 0, "blur": "{blur}", "position": {"x": "{dist}", "y": 0, "unit": "em"}}),
       defaults=ch(0.04, 0.5, "easeOut", "backward"), params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 16),
                                                              p_scalar("dist", "Distance", "em", 0, 4, 0.05, 0.8)],
       flags={"mirrorForOut": False}, category="character")
preset("blur-shrink", "Blur Shrink", SB + ["zoom"], reveal({"opacity": 0, "blur": "{blur}", "scale": "{from}"}),
       defaults={"unit": "block", "duration": 0.6, "ease": "easeOut"},
       params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 20), p_scalar("from", "Start size", "%", 100, 400, 5, 180)],
       category="basic")
preset("blur-drop", "Blur Drop", SB + ["move"],
       reveal({"opacity": 0, "blur": "{blur}", "position": {"x": 0, "y": {"$": "height", "mul": -1}, "unit": "em"}}),
       defaults=ch(0.04, 0.5, "easeOut"), params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 14),
                                                  p_scalar("height", "Height", "em", 0, 3, 0.05, 0.7)],
       category="character")
preset("quick-sink", "Quick Sink", SB + ["move"],
       reveal({"opacity": 0, "blur": 12, "position": {"x": 0, "y": -0.25, "unit": "box"}}),
       defaults={"unit": "block", "duration": 0.3, "ease": "easeOut"}, category="basic")
preset("evaporate", "Evaporate", SB + ["vfx"],
       reveal({"opacity": 0, "blur": "{blur}", "scale": 125,
               "position": {"x": 0, "y": {"$": "height", "mul": -1}, "unit": "em"}}),
       defaults=ch(0.03, 0.7, "easeOut", "random"), flags={"mirrorForOut": False},
       params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 16), p_scalar("height", "Drift up", "em", 0, 3, 0.05, 0.8)],
       category="character")
preset("dissolve", "Dissolve", SB + ["vfx"], reveal({"opacity": 0, "blur": "{blur}", "scale": 150}),
       defaults=ch(0.025, 0.6, "smooth", "random"), params=[p_scalar("blur", "Blur", "px", 0, 48, 1, 30)],
       category="character")
preset("focus-pull", "Focus Pull", SB, reveal({"opacity": 0, "blur": "{blur}", "scale": 105}),
       defaults={"unit": "block", "duration": 1.0, "ease": "smooth"}, params=[p_scalar("blur", "Blur", "px", 0, 64, 1, 40)],
       category="basic")
preset("fade-by-line", "Fade by Line", SB + ["move"],
       reveal({"opacity": 0, "position": {"x": 0, "y": 0.3, "unit": "em"}}),
       defaults={"unit": "line", "stagger": 0.25, "duration": 0.6, "ease": "smooth"}, category="basic",
       sample="First line\nSecond line")
preset("random-fade", "Random", SB, reveal({"opacity": 0}), defaults=ch(0.04, 0.4, "smooth", "random"),
       category="character")
preset("random-words", "Random 2", SB, reveal({"opacity": 0, "scale": 90}),
       defaults={"unit": "word", "stagger": 0.1, "duration": 0.4, "ease": "smooth", "order": "random"},
       category="word", sample="Words in any order")
preset("appearing", "Appearing", SB, reveal({"opacity": 0, "scale": 90}),
       defaults={"unit": "word", "stagger": 0.12, "duration": 0.45, "ease": "easeOut"}, category="word")

# ----- Zoom -----------------------------------------------------------------------------------
Z = ["zoom"]
preset("zoom-letters", "Zoom In by Letter", Z + ["trending"], reveal({"opacity": 0, "scale": 0}),
       defaults=ch(0.04, 0.4, "back"), category="character")
preset("cross-zoom", "Cross Zoom", Z, reveal({"opacity": 0, "scale": 300, "blur": 12}),
       defaults={"unit": "block", "duration": 0.5, "ease": "easeOut"}, category="basic")
preset("enlarge", "Enlarge", Z, reveal({"opacity": 0, "scale": "{from}"}), defaults=ch(0.03, 0.45, "easeOut"),
       params=[p_scalar("from", "Start size", "%", 100, 400, 5, 250)], category="character")
preset("round-zoom", "Round Zoom", Z + ["rotate"], reveal({"opacity": 0, "scale": 0, "rotation": 180}),
       defaults=ch(0.04, 0.5, "back"), category="character")
preset("zoom-out-words", "Zoom Out by Word", Z, reveal({"opacity": 0, "scale": 160}),
       defaults={"unit": "word", "stagger": 0.1, "duration": 0.45, "ease": "easeOut"}, category="word")
preset("fly-to-zoom", "Fly to Zoom", Z + ["move"],
       reveal({"opacity": 0, "scale": 20, "position": {"x": 0, "y": 0.3, "unit": "box"}}),
       defaults={"unit": "block", "duration": 0.6, "ease": "easeOut"}, category="basic")
preset("zoom-punch", "Zoom Punch", Z + ["bounce", "trending"], reveal({"opacity": 0, "scale": 135}),
       defaults={"unit": "block", "duration": 0.25, "ease": "back"}, category="basic")
preset("squeeze-in", "Squeeze In", Z, reveal({"opacity": 0, "scaleX": 250, "scaleY": 40}),
       defaults={"unit": "block", "duration": 0.45, "ease": "easeOut"}, category="basic")
preset("dolly-zoom", "Dolly Zoom", Z, reveal({"opacity": 0, "scale": 70, "tracking": 0.4, "trackingUnit": "em"}),
       defaults={"unit": "block", "duration": 0.9, "ease": "smooth"}, category="basic")

# ----- Slide & move -------------------------------------------------------------------------
M = ["move"]
preset("raise-up", "Raise Up", M + ["trending"], reveal({"opacity": 0, "position": {"x": 0, "y": 0.8, "unit": "em"}}),
       defaults={"unit": "word", "stagger": 0.08, "duration": 0.5, "ease": "back"}, category="word")
preset("move-left", "Move to Left", M, reveal({"opacity": 0, "position": {"x": 0.3, "y": 0, "unit": "box"}}),
       defaults={"unit": "block", "duration": 0.5, "ease": "easeOut"}, category="basic")
preset("move-right", "Move to Right", M, reveal({"opacity": 0, "position": {"x": -0.3, "y": 0, "unit": "box"}}),
       defaults={"unit": "block", "duration": 0.5, "ease": "easeOut"}, category="basic")
preset("upward-float", "Upward Float", M, reveal({"opacity": 0, "position": {"x": 0, "y": 0.5, "unit": "em"}}),
       defaults={"unit": "line", "stagger": 0.15, "duration": 0.9, "ease": "smooth"}, category="basic")
preset("drop-in", "Drop In", M + ["bounce"],
       [{"selectors": [stagger(ease="bounce")], "props": {"position": {"x": 0, "y": -1.2, "unit": "em"}}},
        {"selectors": [stagger(durationUs={"$": "duration", "mul": 250000}, ease="linear")], "props": {"opacity": 0}}],
       defaults=ch(0.05, 0.7, "bounce"), flags={"easeLocked": True}, category="character")
preset("jump-from-bottom", "Jump from Bottom", M + ["bounce"],
       reveal({"opacity": 0, "position": {"x": 0, "y": 1.2, "unit": "em"}}), defaults=ch(0.04, 0.5, "back"),
       category="character")
preset("down-insert", "Down Insert", M, reveal({"opacity": 0, "position": {"x": 0, "y": -0.8, "unit": "em"}}),
       defaults=ch(0.03, 0.4, "easeOut"), category="character")
preset("left-side-in", "Left Side In", M, reveal({"opacity": 0, "position": {"x": -1.0, "y": 0, "unit": "em"}}),
       defaults=ch(0.03, 0.45, "easeOut"), flags={"mirrorForOut": False}, category="character")
preset("letter-shift", "Letter Shift", M, reveal({"opacity": 0, "skew": -20, "position": {"x": 0.6, "y": 0, "unit": "em"}}),
       defaults=ch(0.03, 0.4, "easeOut"), category="character")
preset("wavy-appear", "Wavy Appear", M + ["bounce"],
       reveal({"opacity": 0, "rotation": 10, "position": {"x": 0, "y": 0.6, "unit": "em"}}),
       defaults=ch(0.05, 0.5, "back"), category="character")
preset("upper-left", "Upper-left In", M, reveal({"opacity": 0, "position": {"x": -0.6, "y": -0.6, "unit": "em"}}),
       defaults=ch(0.03, 0.45, "easeOut"), category="character")
preset("slide-stack", "Slide Stack", M, reveal({"opacity": 0, "position": {"x": -0.4, "y": 0, "unit": "box"}}),
       defaults={"unit": "line", "stagger": 0.15, "duration": 0.5, "ease": "easeOut"}, category="basic",
       sample="Line one\nLine two")
preset("rise-and-settle", "Rise & Settle", M, reveal({"opacity": 0, "scale": 96, "position": {"x": 0, "y": 0.2, "unit": "box"}}),
       defaults={"unit": "block", "duration": 0.7, "ease": "smooth"}, category="basic")

# ----- Rotate & flip ---------------------------------------------------------------------
R = ["rotate"]
preset("left-roll", "Left Roll", R, reveal({"opacity": 0, "rotation": -90, "position": {"x": -0.5, "y": 0, "unit": "em"}}),
       defaults=ch(0.04, 0.45, "easeOut"), category="character")
preset("right-roll", "Right Roll", R, reveal({"opacity": 0, "rotation": 90, "position": {"x": 0.5, "y": 0, "unit": "em"}}),
       defaults=ch(0.04, 0.45, "easeOut", "backward"), category="character")
preset("clockwise", "Clockwise", R + ["zoom"], reveal({"opacity": 0, "rotation": -180, "scale": 0}),
       defaults={"unit": "block", "duration": 0.6, "ease": "easeOut"}, category="basic")
preset("twisted-in", "Twisted In", R, reveal({"opacity": 0, "rotation": 180, "scale": 30}),
       defaults=ch(0.03, 0.5, "easeOut", "random"), category="character")
preset("pinwheel", "Pinwheel", R, reveal({"opacity": 0, "rotation": 360, "scale": 0}),
       defaults=ch(0.03, 0.6, "easeOut", "centerOut"), category="character")
preset("cylinder", "Cylinder", R, reveal({"opacity": 0, "scaleY": 0, "position": {"x": 0, "y": 0.4, "unit": "em"}}),
       defaults=ch(0.03, 0.4, "easeOut"), category="character")
preset("flip-up", "Flip Up", R + ["trending"], reveal({"opacity": 0, "scaleY": 0}),
       defaults=ch(0.04, 0.45, "back"), category="character")
preset("swing-down", "Swing Down", R, reveal({"opacity": 0, "rotation": -60, "position": {"x": 0, "y": -0.5, "unit": "em"}}),
       defaults={"unit": "word", "stagger": 0.1, "duration": 0.55, "ease": "back"}, category="word")
preset("rotate-in", "Rotate In", R, reveal({"opacity": 0, "rotation": 90}),
       defaults={"unit": "word", "stagger": 0.1, "duration": 0.45, "ease": "easeOut"}, category="word")
preset("card-flip", "Card Flip", R, reveal({"opacity": 0, "scaleX": 0, "skew": 15}),
       defaults={"unit": "block", "duration": 0.5, "ease": "back"}, category="basic")

# ----- Bounce & pop ------------------------------------------------------------------------
B = ["bounce"]
preset("text-bounce", "Text Bounce", B,
       [{"selectors": [stagger(ease="bounce")], "props": {"position": {"x": 0, "y": -1.0, "unit": "em"}}},
        {"selectors": [stagger(durationUs={"$": "duration", "mul": 250000}, ease="linear")], "props": {"opacity": 0}}],
       defaults=ch(0.05, 0.7, "bounce"), flags={"easeLocked": True}, category="character")
preset("bounce-words", "Bounce Text", B,
       [{"selectors": [stagger(ease="bounce")], "props": {"position": {"x": 0, "y": -0.25, "unit": "box"}}},
        {"selectors": [stagger(durationUs={"$": "duration", "mul": 250000}, ease="linear")], "props": {"opacity": 0}}],
       defaults={"unit": "word", "stagger": 0.12, "duration": 0.7, "ease": "bounce"}, flags={"easeLocked": True},
       category="word")
preset("ghost-pop", "Ghost Pop", B + ["fadeBlur"], reveal({"opacity": 0, "scale": 0, "blur": 8}),
       defaults=ch(0.03, 0.4, "back", "random"), category="character")
preset("jelly-pop", "Jelly Pop", B, reveal({"opacity": 0, "scaleX": 160, "scaleY": 40}),
       defaults=ch(0.04, 0.5, "back"), category="character")
preset("boom", "Boom", B + ["zoom"], reveal({"opacity": 0, "scale": 250, "blur": 6}),
       defaults={"unit": "block", "duration": 0.35, "ease": "back"}, category="basic")
preset("spring-letters", "Spring Letters", B + ["trending"],
       reveal({"opacity": 0, "scaleY": 0, "position": {"x": 0, "y": 0.5, "unit": "em"}}),
       defaults=ch(0.04, 0.55, "back"), category="character")
preset("bubble-pop", "Bubble Pop", B, reveal({"opacity": 0, "scale": 0, "position": {"x": 0, "y": 0.4, "unit": "em"}}),
       defaults=ch(0.05, 0.45, "back", "random"), category="character")

# ----- Wipe & reveal ---------------------------------------------------------------------------
W = ["reveal"]
LOCK = {"unitLocked": True, "orderLocked": True, "mirrorForOut": False}
SOFT = p_scalar("softness", "Softness", "", 0, 1, 0.05, 0.15)
preset("linear-wipe", "Linear Wipe", W + ["trending"], reveal({"wipe": {"enabled": True, "angleDeg": 0, "softness": "{softness}"}}),
       defaults={"unit": "block", "duration": 0.6, "ease": "easeInOut"}, flags=LOCK, params=[SOFT], category="basic")
preset("wipe-down", "Wipe Down", W, reveal({"wipe": {"enabled": True, "angleDeg": 90, "softness": "{softness}"}}),
       defaults={"unit": "block", "duration": 0.6, "ease": "easeInOut"}, flags=LOCK, params=[SOFT], category="basic")
preset("wipe-left", "Wipe Left", W, reveal({"wipe": {"enabled": True, "angleDeg": 180, "softness": "{softness}"}}),
       defaults={"unit": "block", "duration": 0.6, "ease": "easeInOut"}, flags=LOCK, params=[SOFT], category="basic")
preset("diagonal-wipe", "Diagonal Wipe", W, reveal({"wipe": {"enabled": True, "angleDeg": -45, "softness": "{softness}"}}),
       defaults={"unit": "block", "duration": 0.7, "ease": "easeInOut"}, flags=LOCK,
       params=[p_scalar("softness", "Softness", "", 0, 1, 0.05, 0.3)], category="basic")
preset("soft-reveal-up", "Soft Reveal Up", W + ["move"],
       reveal({"wipe": {"enabled": True, "angleDeg": -90, "softness": 0.6}, "position": {"x": 0, "y": 0.15, "unit": "em"}}),
       defaults={"unit": "block", "duration": 0.8, "ease": "smooth"}, flags=LOCK, category="basic")
preset("blur-wipe", "Blur Wipe", W + ["fadeBlur"],
       reveal({"wipe": {"enabled": True, "angleDeg": 0, "softness": 0.5}, "blur": 10}),
       defaults={"unit": "block", "duration": 0.8, "ease": "smooth"}, flags=LOCK, category="basic")

# ----- Glitch & VFX, light & colour -----------------------------------------------------
def flicker_in(name, label, gallery, props, color_default, extra_params=None):
    """A stagger reveal whose opacity is broken up by noise while it arrives (no curves, so the
    fitted timing and the Out mirror work like every other reveal)."""
    preset(name, label, gallery,
           [{"selectors": [stagger(ease="easeIn")], "props": dict({"opacity": 0, "fillColor": "{color}"}, **props)},
            {"selectors": [stagger(ease="linear"),
                           wiggle("{unit}", wave="noise", hz="{rate}", phase=97, lo=0, hi=100, mode="intersect")],
             "props": {"opacity": 0}}],
           defaults={"unit": "block", "duration": 0.9, "ease": "easeOut"},
           params=[p_color("color", "Colour", color_default),
                   p_scalar("rate", "Flicker rate", "Hz", 2, 30, 1, 14)] + (extra_params or []),
           category="light")


flicker_in("electric-flicker", "Electric Flicker", ["vfx", "light"], {"blur": 3}, "#ff6ef3ff")
flicker_in("neon-on", "Neon On", ["light", "vfx", "trending"], {}, "#ffff2bd6")
flicker_in("lightning", "Lightning", ["vfx", "light"], {"scale": 112}, "#ffbfe9ff")

preset("glitch-shift", "Glitch Shift", ["vfx"],
       reveal({"opacity": 0, "skew": 30, "position": {"x": 0.4, "y": 0, "unit": "em"}, "fillColor": "{color}"}),
       defaults=ch(0.02, 0.25, "linear", "random"), params=[p_color("color", "Glitch colour", "#ff00f0ff")],
       category="kinetic")
preset("digital-scatter", "Digital Scatter", ["vfx"],
       reveal({"opacity": 0, "blur": 6, "scatter": {"x": 2.0, "y": 0.6, "rotation": 0, "scale": 0, "seed": 3}}),
       defaults=ch(0.02, 0.5, "easeOut", "random"), category="character")
preset("letter-bat", "Letter Bat", ["vfx", "move"],
       reveal({"opacity": 0, "scatter": {"x": 1.2, "y": 1.6, "rotation": 60, "scale": 40, "seed": 7}, "skew": 25}),
       defaults=ch(0.03, 0.55, "back", "random"), category="character")
preset("gold-shine", "Gold Shine", ["light"],
       [{"selectors": ["stagger"], "props": {"opacity": 0, "position": {"x": 0, "y": 0.2, "unit": "em"}}},
        {"selectors": [stagger(durationUs={"$": "decay", "mul": 1000000}, ease="linear")], "props": {"fillColor": "{color}"}}],
       defaults=ch(0.04, 0.4, "easeOut"),
       params=[p_color("color", "Shine colour", "#ffffc93c"), p_scalar("decay", "Shine fades over", "s", 0.05, 2, 0.05, 0.6)],
       category="colour")
preset("colour-pop", "Colour Pop", ["light", "bounce"],
       reveal({"opacity": 0, "scale": 50, "fillColor": "{color}"}), defaults=ch(0.04, 0.4, "back"),
       params=[p_color("color", "Colour", "#ffff2bd6")], category="colour")
preset("frost-in", "Frost In", ["light", "fadeBlur"],
       reveal({"opacity": 0, "blur": 12, "scale": 120, "fillColor": "#ff9be7ff"}), defaults=ch(0.03, 0.6, "smooth", "random"),
       category="colour")
preset("flame-in", "Flame In", ["light", "vfx"],
       reveal({"opacity": 0, "blur": 6, "fillColor": "#ffff6a00", "position": {"x": 0, "y": 0.4, "unit": "em"}}),
       defaults=ch(0.03, 0.5, "easeOut", "random"), category="colour")
preset("sparkle-in", "Sparkle In", ["light", "vfx"],
       reveal({"opacity": 0, "scale": 0, "rotation": 90, "fillColor": "#ffffffff", "blur": 4}),
       defaults=ch(0.03, 0.35, "back", "random"), category="colour")

# ----- Loop ----------------------------------------------------------------------------------


def loop(name, label, gallery, animators, params, sample=None, category="kinetic"):
    preset(name, label, gallery, animators, slots=("loop",), params=params, sample=sample, category=category)


def amt(pid, label, unit, lo, hi, step, default):
    return p_scalar(pid, label, unit, lo, hi, step, default)


loop("heartbeat", "Heartbeat", ["motion", "trending"],
     [{"selectors": [wiggle("block", hz="{speed}", lo=0, hi=100, wave="triangle")],
       "props": {"scale": {"$": "amount", "add": 100}}}],
     [amt("amount", "Beat", "%", 0, 40, 1, 9), dict(SPEED, default=1.2)])
loop("text-ripple", "Text Ripple", ["motion", "trending"],
     [{"selectors": [wiggle("character", phase=30, lo=0, hi=100)], "props": {"scale": {"$": "amount", "add": 100}}}],
     [amt("amount", "Ripple", "%", 0, 60, 1, 15), dict(SPEED, default=1.0)])
loop("trembling", "Trembling", ["vfx"],
     [{"selectors": [wiggle("character", wave="noise", phase=97)],
       "props": {"position": {"x": "{amount}", "y": "{amount}", "unit": "px"}}}],
     [amt("amount", "Amount", "px", 0, 8, 0.5, 1.2), dict(SPEED, default=20, max=40)])
loop("blinking", "Blinking", ["vfx"],
     [{"selectors": [wiggle("block", wave="triangle", lo=0, hi=100)], "props": {"opacity": {"$": "depth", "mul": -100, "add": 100}}}],
     [amt("depth", "Depth", "", 0, 1, 0.05, 0.8), dict(SPEED, default=1.5)])
loop("up-roll", "Up Roll", ["motion"],
     [{"selectors": [wiggle("character", phase=45, lo=0, hi=100)],
       "props": {"position": {"x": 0, "y": {"$": "amount", "mul": -1}, "unit": "em"}}}],
     [amt("amount", "Height", "em", 0, 1, 0.01, 0.15), dict(SPEED, default=1.0)])
loop("down-roll", "Down Roll", ["motion"],
     [{"selectors": [wiggle("character", phase=45, lo=0, hi=100)],
       "props": {"position": {"x": 0, "y": "{amount}", "unit": "em"}}}],
     [amt("amount", "Depth", "em", 0, 1, 0.01, 0.15), dict(SPEED, default=1.0)])
loop("left-roll-loop", "Left Roll", ["motion"],
     [{"selectors": [wiggle("character", phase=40)], "props": {"rotation": {"$": "angle", "mul": -1}}}],
     [amt("angle", "Angle", "°", 0, 45, 1, 12), dict(SPEED, default=0.8)])
loop("right-roll-loop", "Right Roll", ["motion"],
     [{"selectors": [wiggle("character", phase=-40)], "props": {"rotation": "{angle}"}}],
     [amt("angle", "Angle", "°", 0, 45, 1, 12), dict(SPEED, default=0.8)])
loop("word-pop", "Word Pop", ["motion"],
     [{"selectors": [wiggle("word", phase=90, lo=0, hi=100)], "props": {"scale": {"$": "amount", "add": 100}}}],
     [amt("amount", "Pop", "%", 0, 60, 1, 12), dict(SPEED, default=0.8)], sample="Pop each word")
loop("bouncing", "Bouncing", ["motion", "trending"],
     [{"selectors": [wiggle("character", phase=40, lo=0, hi=100)],
       "props": {"position": {"x": 0, "y": {"$": "amount", "mul": -1}, "unit": "em"}}}],
     [amt("amount", "Height", "em", 0, 1.5, 0.01, 0.25), dict(SPEED, default=1.6)])
loop("strong-vibration", "Strong Vibration", ["vfx"],
     [{"selectors": [wiggle("block", wave="noise", phase=97)],
       "props": {"position": {"x": "{amount}", "y": "{amount}", "unit": "px"}, "rotation": 1.5}}],
     [amt("amount", "Amount", "px", 0, 30, 0.5, 6), dict(SPEED, default=25, max=40)])
loop("glitch-loop", "Glitch", ["vfx", "trending"],
     [{"selectors": [wiggle("character", wave="noise", phase=97, lo=-100, hi=100)],
       "props": {"skew": "{skew}", "position": {"x": 0.04, "y": 0, "unit": "em"}}}],
     [amt("skew", "Skew", "°", 0, 60, 1, 14), dict(SPEED, default=10, max=30)])
loop("rotate-blur", "Rotate Blur", ["motion", "vfx"],
     [{"selectors": [wiggle("block")], "props": {"rotation": "{angle}"}},
      {"selectors": [wiggle("block", lo=0, hi=100)], "props": {"blur": "{blur}"}}],
     [amt("angle", "Angle", "°", 0, 30, 0.5, 5), amt("blur", "Blur", "px", 0, 20, 0.5, 3), dict(SPEED, default=0.7)])
loop("text-zoom", "Text Zoom", ["motion"],
     [{"selectors": [wiggle("block", lo=0, hi=100)], "props": {"scale": {"$": "amount", "add": 100}}}],
     [amt("amount", "Zoom", "%", 0, 40, 1, 8), dict(SPEED, default=0.5)])
loop("rainbow-wave", "Rainbow Wave", ["light", "trending"],
     [{"selectors": [wiggle("character", phase=40, lo=0, hi=100)], "props": {"fillColor": "{colorA}"}},
      {"selectors": [wiggle("character", phase=40, lo=0, hi=100, mode=None, hz="{speed}") | {"temporalPhaseDeg": 180}],
       "props": {"fillColor": "{colorB}"}}],
     [p_color("colorA", "Colour A", "#ffff3b3b"), p_color("colorB", "Colour B", "#ff3bb0ff"), dict(SPEED, default=0.6)],
     category="colour")
loop("neon-breath", "Neon Breath", ["light"],
     [{"selectors": [wiggle("block", lo=0, hi=100)], "props": {"blur": "{blur}", "opacity": 80}}],
     [amt("blur", "Glow", "px", 0, 20, 0.5, 5), dict(SPEED, default=0.5)], category="light")
loop("jello", "Jello", ["motion"],
     [{"selectors": [wiggle("character", phase=50)], "props": {"scaleX": {"$": "amount", "add": 100},
                                                            "scaleY": {"$": "amount", "mul": -1, "add": 100}}}],
     [amt("amount", "Squash", "%", 0, 40, 1, 12), dict(SPEED, default=1.2)])
loop("tilt-wave", "Tilt Wave", ["motion"],
     [{"selectors": [wiggle("word", phase=70)], "props": {"rotation": "{angle}"}}],
     [amt("angle", "Angle", "°", 0, 30, 0.5, 5), dict(SPEED, default=0.6)], sample="Tilt the words")
loop("heat-haze", "Heat Haze", ["vfx"],
     [{"selectors": [wiggle("character", wave="noise", phase=97)],
       "props": {"position": {"x": 0, "y": "{amount}", "unit": "px"}, "blur": 1.5}}],
     [amt("amount", "Amount", "px", 0, 8, 0.5, 1.5), dict(SPEED, default=8, max=30)])
loop("pendulum", "Pendulum", ["motion"],
     [{"selectors": [wiggle("block")], "props": {"rotation": "{angle}"}}],
     [amt("angle", "Angle", "°", 0, 45, 0.5, 8), dict(SPEED, default=0.5)])
loop("drift-loop", "Drift", ["motion"],
     [{"selectors": [wiggle("block")], "props": {"position": {"x": "{amount}", "y": 0, "unit": "em"}}},
      {"selectors": [wiggle("block", hz={"$": "speed", "mul": 0.7})], "props": {"position": {"x": 0, "y": {"$": "amount", "mul": 0.5}, "unit": "em"}}}],
     [amt("amount", "Amount", "em", 0, 1, 0.01, 0.1), dict(SPEED, default=0.3)])
loop("typing-dots", "Fade Type", ["vfx"],
     [{"selectors": [wiggle("character", phase=60, lo=0, hi=100)], "props": {"opacity": {"$": "depth", "mul": -100, "add": 100}}}],
     [amt("depth", "Depth", "", 0, 1, 0.05, 0.6), dict(SPEED, default=1.0)])

json.dump(written, sys.stdout, indent=0)
