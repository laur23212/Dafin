#!/usr/bin/env python3
"""Builds presets/title-index.json: one Titles panel category and hidden search tags per built-in title.

The index is plain data, read by src/core/text/TitleIndex.cpp. Each title (a text style JSON in
presets/text-styles, a Drift text pack in src/core/text/TextStyle.cpp, a Scene Title in
tools/scene-ref/scenes) gets one entry:

    "chatgpt.cinematic-reveal": {"category": "cinematic", "tags": ["gold", "ivory", "serif", ...]}

Tags are never shown in the app; search matches the title's name first, then these tags.
They are read from the title itself: its colours (fill, outline, glow, box), its font (serif,
condensed, mono, rounded...), weight and case, its motion (pop, slide, typewriter...), its own
category and words in its name or description, plus synonyms (cowboy for western, gray for grey).

Usage (from the repository root):
    python3 tools/titles/build_title_index.py            add entries for new titles, keep the rest
    python3 tools/titles/build_title_index.py --rebuild  regenerate every entry not marked "keep"
    python3 tools/titles/build_title_index.py --check    exit 1 if a built-in title has no entry

Hand edits: change an entry in presets/title-index.json and add "keep": true, so --rebuild leaves it
alone. New categories: add them to CATEGORIES below (and to the index), then map raw categories or
words to them in CATEGORY_MAP / CATEGORY_WORDS.
"""
import colorsys
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INDEX = ROOT / "presets" / "title-index.json"
STYLES = ROOT / "presets" / "text-styles"
SCENES = ROOT / "tools" / "scene-ref" / "scenes"
PACKS_CPP = ROOT / "src" / "core" / "text" / "TextStyle.cpp"

# The panel's category chips, in order. A title has exactly one.
CATEGORIES = [
    ("basic", "Basic"),
    ("animated", "Animated"),
    ("cinematic", "Cinematic"),
    ("lower-thirds", "Lower thirds"),
    ("social", "Social & Creator"),
    ("captions", "Captions"),
    ("neon", "Neon & Glow"),
    ("retro", "Retro & Vintage"),
    ("western", "Western"),
    ("elegant", "Elegant"),
    ("holidays", "Holidays"),
    ("sacred", "Sacred & Heritage"),
    ("romanian", "Romanian & Folk"),
    ("playful", "Kids & Playful"),
    ("gaming", "Gaming & Tech"),
    ("sports", "Sports & Events"),
    ("business", "Business & Data"),
    ("editorial", "Editorial & News"),
    ("tutorial", "Tutorial & Callouts"),
    ("highlights", "Highlights"),
    ("shortcuts", "Keyboard & Shortcuts"),
    ("credits", "End cards & Credits"),
]
CATEGORY_IDS = {c for c, _ in CATEGORIES}

# A title's own "category" field (text styles and scenes) -> panel category. Also written into the
# index, so a title installed later (no entry of its own) still lands somewhere sensible.
CATEGORY_MAP = {
    "accessibility": "captions", "business": "business", "business-explainers": "business",
    "captions": "captions", "captions-subtitles": "captions", "charity": "sports",
    "cinematic": "cinematic", "cinematic-premium": "cinematic", "commerce": "social",
    "community": "sports", "cooking": "social", "countdown": "sports", "creator": "social",
    "creator-social": "social", "credits": "credits", "data": "business", "diy": "tutorial",
    "documentary": "editorial", "editorial": "editorial", "editorial-documentary": "editorial",
    "education": "tutorial", "elegant": "elegant", "end-cards-credits": "credits",
    "essential-titles": "basic", "events": "sports", "events-sports": "sports",
    "fashion": "elegant", "fast-decorated": "animated", "fast-titles": "basic", "fitness": "sports",
    "gaming": "gaming", "gaming-tech": "gaming", "horror": "cinematic", "kids": "playful",
    "kinetic": "animated", "lifestyle": "social", "livestream": "social", "lower-thirds": "lower-thirds",
    "minimal": "basic", "modern": "basic", "music": "social", "nature": "editorial", "news": "editorial",
    "podcast": "social", "product": "business", "product-reviews": "social", "professional": "business",
    "real-estate": "business", "research": "business", "retro": "retro", "reviews": "social",
    "shopping": "social", "social": "social", "sport": "sports", "sports": "sports", "tech": "gaming",
    "technical": "business", "technology": "gaming", "text-accents": "highlights", "titles": "basic",
    "travel": "social", "tutorial": "tutorial", "tutorial-callouts": "tutorial", "utility": "basic",
    "v2-condensed": "basic", "v2-editorial": "editorial", "v2-heritage": "retro", "v2-monospace": "gaming",
    "v2-playful": "playful", "v2-poster": "retro", "v2-signature": "elegant", "v3-documentary": "editorial",
    "v3-gaming": "gaming", "v3-impact": "animated", "v3-lifestyle": "social", "v3-tutorial": "tutorial",
    "v3-typewriter": "retro", "vintage": "retro", "wedding": "elegant",
    # Scene Title categories
    "Anchors": "tutorial", "Callouts": "tutorial", "Chapter Titles": "cinematic",
    "Cinematic Titles": "cinematic", "Creative": "animated", "Data Titles": "business",
    "Editorial Titles": "editorial", "Expressive Titles": "animated", "Favourites": "animated",
    "Golden Run": "animated", "Highlights": "highlights", "Instructional Titles": "tutorial",
    "Keyboard Shortcuts": "shortcuts", "Library": "animated", "Location Titles": "editorial",
    "Lower Thirds": "lower-thirds", "Tutorial Titles": "tutorial",
    # Stages 77–88
    "Social": "social", "Elegant": "elegant", "Cinematic": "cinematic", "Business": "business",
    "Editorial": "editorial", "Holidays": "holidays", "Sacred": "sacred", "Romanian": "romanian",
    "christmas": "holidays", "holiday": "holidays", "orthodox": "sacred", "religious": "sacred",
    "romanian": "romanian", "folk": "romanian",
}

# Words in a title's name or description that decide its category before CATEGORY_MAP does.
CATEGORY_WORDS = [
    ("western", r"\b(western|cowboy|rodeo|saloon|wild west|frontier|wanted poster)\b"),
    ("neon", r"\bneon\b"),
    ("lower-thirds", r"\blower[- ]third"),
    ("credits", r"\b(end card|end screen|credits roll|closing credits)\b"),
    ("retro", r"\b(retro|vintage|80s|90s|70s|typewriter|old texture|halftone|vhs|arcade)\b"),
]

# Use-case words and synonyms per panel category (added to every title in it).
CATEGORY_TAGS = {
    "basic": ["simple", "clean", "plain", "basic", "essential"],
    "animated": ["animated", "kinetic", "motion", "moving", "dynamic"],
    "cinematic": ["cinematic", "movie", "film", "trailer", "epic", "dramatic"],
    "lower-thirds": ["lower third", "name", "nameplate", "speaker", "interview", "identity"],
    "social": ["social", "creator", "youtube", "tiktok", "instagram", "reels", "shorts", "vlog"],
    "captions": ["caption", "subtitle", "subtitles", "cc", "readable", "accessibility"],
    "neon": ["neon", "glow", "glowing", "light", "night", "club"],
    "retro": ["retro", "vintage", "old school", "nostalgic", "classic"],
    "western": ["western", "cowboy", "wild west", "rustic", "country", "desert", "wanted"],
    "elegant": ["elegant", "luxury", "classy", "premium", "graceful"],
    "holidays": ["holiday", "holidays", "christmas", "xmas", "winter", "festive", "greeting", "season",
                 "new year", "craciun", "sarbatori"],
    "sacred": ["orthodox", "church", "liturgy", "prayer", "faith", "religious", "sacred", "icon",
               "heritage", "biserica", "rugaciune", "liturgical"],
    "romanian": ["romania", "romanian", "folk", "traditional", "tradition", "national", "heritage",
                 "1 decembrie", "unire", "traditie", "romania day"],
    "playful": ["playful", "fun", "kids", "cute", "cartoon", "friendly"],
    "gaming": ["gaming", "game", "gamer", "esports", "tech", "digital", "stream"],
    "sports": ["sports", "event", "match", "score", "energy", "competition"],
    "business": ["business", "corporate", "professional", "company", "data", "explainer"],
    "editorial": ["editorial", "news", "documentary", "journalism", "report", "magazine"],
    "tutorial": ["tutorial", "how to", "lesson", "education", "learning", "callout", "step"],
    "highlights": ["highlight", "marker", "emphasis", "underline", "accent"],
    "shortcuts": ["keyboard", "shortcut", "keys", "hotkey", "keycap", "computer", "software"],
    "credits": ["credits", "end card", "outro", "ending", "closing"],
}

# Raw categories that carry their own use-case words (beyond the panel category's).
RAW_TAGS = {
    "cooking": ["cooking", "food", "recipe", "kitchen"], "travel": ["travel", "trip", "journey", "location"],
    "fitness": ["fitness", "workout", "gym", "health"], "music": ["music", "song", "artist", "band"],
    "podcast": ["podcast", "episode", "audio", "talk"], "wedding": ["wedding", "love", "romantic", "marriage"],
    "real-estate": ["real estate", "house", "property", "home"], "kids": ["children", "school"],
    "education": ["school", "classroom", "teacher", "study"], "news": ["breaking", "headline"],
    "horror": ["horror", "scary", "spooky", "dark", "halloween"], "charity": ["charity", "donation", "cause"],
    "shopping": ["shopping", "sale", "shop", "price"], "commerce": ["sale", "shop", "store", "price"],
    "product-reviews": ["review", "product", "unboxing", "rating"], "reviews": ["review", "rating"],
    "livestream": ["livestream", "live", "stream", "twitch"], "countdown": ["countdown", "timer"],
    "nature": ["nature", "outdoor", "wildlife"], "fashion": ["fashion", "style", "beauty"],
    "research": ["research", "science", "study"], "data": ["chart", "statistics", "numbers"],
    "accessibility": ["accessible", "high contrast", "readable"], "diy": ["diy", "craft", "maker"],
    "community": ["community", "local"], "lifestyle": ["lifestyle", "daily"],
}

FONT_LOOKS = {
    "Inter": ["sans", "modern", "clean"], "Inter Display": ["sans", "modern", "display"],
    "DM Sans": ["sans", "modern", "geometric"], "Lato": ["sans", "friendly"], "Cabin": ["sans", "humanist"],
    "PT Sans": ["sans"], "PT Sans Narrow": ["sans", "condensed", "narrow"], "Noto Sans": ["sans"],
    "Noto Sans Display": ["sans", "display"], "Noto Sans Display SemiCondensed": ["sans", "condensed"],
    "Montserrat": ["sans", "geometric", "modern"], "Poppins": ["sans", "geometric", "rounded"],
    "Outfit": ["sans", "geometric", "modern"], "Source Sans 3": ["sans"], "Rubik": ["sans", "rounded"],
    "Kanit": ["sans", "thai", "techno"], "League Spartan": ["sans", "geometric", "heavy"],
    "Plus Jakarta Sans": ["sans", "modern"], "Ubuntu": ["sans", "humanist"],
    "Oswald": ["condensed", "tall", "narrow", "poster"], "Roboto Condensed": ["condensed", "narrow"],
    "Open Sans Condensed": ["condensed", "narrow"], "Bebas Neue": ["condensed", "tall", "caps", "poster"],
    "Anton": ["condensed", "tall", "heavy", "poster", "impact"],
    "Noto Serif": ["serif", "classic", "book"], "Noto Serif Display": ["serif", "display", "classic"],
    "EB Garamond": ["serif", "classic", "old style", "book"], "Playfair Display": ["serif", "elegant", "fashion"],
    "Cinzel": ["serif", "roman", "epic", "classical"], "Cormorant Garamond": ["serif", "elegant", "delicate"],
    "Bodoni Moda": ["serif", "didone", "fashion", "elegant"], "GFS Didot": ["serif", "didone", "greek", "elegant"],
    "GFS Neohellenic": ["sans", "greek"], "PT Serif": ["serif"], "Charis SIL": ["serif", "book"],
    "Gentium Book Plus": ["serif", "book"], "Amiri": ["serif", "arabic", "calligraphic"],
    "FreeSerif": ["serif"],
    "Roboto Slab": ["slab", "slab serif", "sturdy", "typewriter"],
    "IBM Plex Mono": ["mono", "monospace", "code", "typewriter", "technical"], "Cousine": ["mono", "monospace", "code"],
    "PT Mono": ["mono", "monospace", "code"],
    "Fredoka": ["rounded", "bubbly", "playful", "friendly"], "Baloo 2": ["rounded", "bubbly", "playful"],
    "Comic Neue": ["comic", "handwritten", "cartoon", "casual"], "Andika": ["rounded", "readable", "school"],
    "Rubik One": ["heavy", "chunky", "rounded"], "Archivo Black": ["heavy", "chunky", "bold"],
    "Lobster Two": ["script", "retro", "brush", "handwritten"], "Pacifico": ["script", "handwritten", "brush", "surf"],
    "Noto Sans Symbols 2": [],
    "Kaushan Script": ["script", "brush", "handwritten", "sporty"], "Caveat Brush": ["handwritten", "brush", "casual"],
    "Amatic SC": ["handwritten", "hand drawn", "tall", "caps", "sketch"], "Shrikhand": ["retro", "bubbly", "italic", "70s"],
    "Sigmar": ["chunky", "cartoon", "heavy", "bold"], "Coiny": ["rounded", "bubbly", "chunky", "playful"],
    "Rammetto One": ["chunky", "soft", "heavy", "friendly"], "Bangers": ["comic", "cartoon", "condensed", "caps"],
    "Varela Round": ["rounded", "geometric", "clean"], "Montserrat Titles": ["sans", "geometric", "modern", "heavy"],
}
# Scene fonts name only a file; the family is in the file name.
FONT_FILES = [("NotoSerifDisplay", "Noto Serif Display"), ("NotoSerif", "Noto Serif"),
              ("NotoSansDisplay", "Noto Sans Display"), ("InterDisplay", "Inter Display"), ("Inter", "Inter"),
              ("EBGaramond", "EB Garamond"), ("RobotoSlab", "Roboto Slab"), ("Lato", "Lato"),
              ("FreeSerif", "FreeSerif"), ("NotoSansSymbols2", "Noto Sans Symbols 2")]

MOTION_TAGS = {
    "fade": ["fade"], "pop": ["pop", "bounce", "punchy"], "rise": ["rise", "slide up"],
    "slide-up": ["slide", "slide up"], "slide-left": ["slide"], "slide-right": ["slide"],
    "blur-in": ["blur", "soft"], "wipe": ["wipe", "reveal"], "type-on-blur": ["typewriter", "typing"],
    "typewriter": ["typewriter", "typing"], "stamp": ["stamp", "punch", "impact"],
    "breathe": ["pulse", "breathing"], "sway": ["sway", "swing"], "tracking-drift": ["spacing", "drift"],
    "rise-by-word": ["word by word"], "bounce": ["bounce", "bouncy"], "wave": ["wave", "wavy"],
    "flicker-in": ["flicker"], "flicker": ["flicker"], "glitch-in": ["glitch"], "jitter": ["shaky", "jitter"],
    "spin-in": ["spin"], "zoom-out": ["zoom"], "drop": ["drop", "fall"], "converge": ["converge"],
    "karaoke-pop": ["karaoke", "word highlight"], "karaoke-bounce": ["karaoke", "word highlight"],
    "flip": ["flip"], "float": ["float"], "rain": ["rain", "letters fall"], "snap-together": ["snap"],
    "blur-in-words": ["blur", "word by word"], "fade-up-char": ["letter by letter"],
}

# Drift's 35 built-in text packs live in C++ (TextStyle.cpp buildPresets); their tags are written by hand
# from that code (fonts, colours, layers, motion).
PACKS = {
    "plain": ("basic", ["plain", "simple", "white", "regular", "default", "normal"]),
    "bold": ("basic", ["bold", "heavy", "white", "simple", "strong"]),
    "title": ("basic", ["title", "headline", "big", "white", "gradient", "heavy", "sans", "geometric", "rise"]),
    "subtitle": ("captions", ["subtitle", "box", "dark box", "black", "white", "sans", "readable", "fade"]),
    "lower-third": ("lower-thirds", ["lower third", "name", "box", "black", "white", "sans", "slide", "nameplate"]),
    "caption": ("captions", ["caption", "condensed", "white", "pop", "bold", "outline"]),
    "quote": ("elegant", ["quote", "serif", "italic", "white", "gradient", "blur", "elegant", "calm"]),
    "impact": ("animated", ["impact", "heavy", "condensed", "stamp", "punch", "loud", "3d", "black", "white"]),
    "pop": ("playful", ["pop", "bounce", "rounded", "white", "black", "outline", "wave", "fun", "bubbly"]),
    "neon": ("neon", ["neon", "cyan", "blue", "glow", "flicker", "condensed", "night", "club", "electric", "sign"]),
    "handwritten": ("elegant", ["handwritten", "script", "cursive", "brush", "typewriter", "white", "love", "personal"]),
    "hormozi": ("social", ["hormozi", "captions", "red", "white", "black", "heavy", "condensed", "loud", "viral"]),
    "one-word-color": ("social", ["one word", "highlight", "red", "white", "heavy", "captions", "accent"]),
    "word-background": ("highlights", ["word background", "highlight", "red", "white", "box", "heavy", "captions"]),
    "sentence-background": ("highlights", ["sentence background", "box", "yellow", "black", "wipe", "highlight", "marker"]),
    "karaoke-pop": ("captions", ["karaoke", "yellow", "white", "heavy", "word highlight", "music", "lyrics", "sing"]),
    "karaoke-highlight": ("captions", ["karaoke", "green", "white", "heavy", "word highlight", "music", "lyrics", "sing"]),
    "mirage": ("animated", ["mirage", "dreamy", "soft", "blur", "breathing", "white", "gradient", "pulse"]),
    "underline": ("highlights", ["underline", "red", "white", "heavy", "slide", "accent"]),
    "bulky": ("animated", ["bulky", "heavy", "chunky", "black", "drop", "fall", "big"]),
    "word-outline": ("animated", ["outline", "hollow", "white", "heavy", "converge"]),
    "gold-luxe": ("elegant", ["gold", "golden", "yellow", "brown", "luxury", "shine", "shiny", "metallic", "serif", "roman", "rich", "premium"]),
    "chrome": ("retro", ["chrome", "metal", "metallic", "silver", "grey", "steel", "heavy", "zoom", "80s"]),
    "retro-3d": ("retro", ["retro", "3d", "80s", "purple", "extrude", "chunky", "drop", "rad", "arcade"]),
    "glitch": ("gaming", ["glitch", "cyber", "digital", "magenta", "pink", "cyan", "rgb", "jitter", "error", "tech"]),
    "comic": ("playful", ["comic", "cartoon", "comic book", "yellow", "black", "white", "3d", "outline", "stamp", "kapow", "superhero"]),
    "fire": ("neon", ["fire", "flame", "hot", "orange", "red", "yellow", "glow", "flicker", "condensed", "burning"]),
    "ice": ("neon", ["ice", "frozen", "cold", "winter", "blue", "light blue", "white", "glow", "condensed", "frost"]),
    "candy": ("playful", ["candy", "sweet", "pink", "rounded", "bubbly", "bounce", "wave", "cute", "girly"]),
    "sticker": ("social", ["sticker", "outline", "white", "red", "black", "spin", "badge", "heavy"]),
    "rainbow": ("playful", ["rainbow", "colorful", "multicolor", "gradient", "pride", "wave", "rain", "heavy"]),
    "cinematic": ("cinematic", ["cinematic", "movie", "film", "trailer", "serif", "elegant", "white", "spacing", "snap"]),
    "holo-shimmer": ("neon", ["holographic", "shimmer", "iridescent", "white", "glow", "flip", "float", "futuristic"]),
    "sketch": ("playful", ["sketch", "drawn", "hand drawn", "pencil", "rough", "outline", "white", "typewriter", "jitter"]),
    "editorial": ("editorial", ["editorial", "magazine", "serif", "didone", "fashion", "underline", "white", "word by word", "elegant"]),
}

# Scene effect names -> what they show (the scene's name alone is often abstract: Pinpoint, Capsule).
SCENE_HINTS = {
    "pricepoint": ["price", "sale", "shop", "cost"], "discount": ["discount", "sale", "offer", "percent", "shop"],
    "countdown": ["countdown", "timer", "numbers"], "rating": ["rating", "stars", "review", "score"],
    "credit": ["credit", "credits", "attribution", "source"], "nameplate": ["name", "lower third", "nameplate"],
    "share": ["share", "social", "follow"], "milestone": ["milestone", "achievement", "goal"],
    "progress": ["progress", "progress bar", "loading", "steps"], "checklist": ["checklist", "list", "todo"],
    "focuslist": ["list", "steps"], "compare": ["compare", "versus", "vs", "comparison"],
    "datecard": ["date", "calendar", "day"], "dateline": ["date", "dateline", "news"],
    "pullquote": ["quote", "pull quote"], "footnote": ["footnote", "note", "small print"],
    "sidenote": ["side note", "note"], "redact": ["redact", "censor", "secret", "classified"],
    "halftone": ["halftone", "comic", "print", "dots", "retro"], "oldtexture": ["old", "vintage", "grunge", "texture", "retro"],
    "film03": ["film", "movie", "frame", "cinematic"], "stamp": ["stamp", "rubber stamp", "approved", "retro"],
    "watercolor": ["watercolor", "paint", "art", "soft"], "brushswipe": ["brush", "paint", "swipe", "stroke"],
    "highlighterpen": ["highlighter", "marker", "pen"], "naturalmarker": ["marker", "pen"],
    "doublemarker": ["marker", "double"], "inkbleed": ["ink", "bleed"], "dryink": ["ink", "dry brush"],
    "handunderline": ["underline", "hand drawn"], "underscore": ["underline", "underscore"],
    "tally": ["tally", "count", "numbers"], "total": ["total", "sum", "numbers"], "ratio": ["ratio", "numbers", "data"],
    "delta": ["change", "difference", "numbers", "data"], "duration": ["duration", "time"],
    "convert": ["convert", "before after"], "trail": ["trail", "path"], "waypoint": ["waypoint", "location", "map"],
    "pinpoint": ["pin", "point", "location"], "signpost": ["sign", "direction"], "section": ["section", "chapter"],
    "dropcap": ["drop cap", "initial", "letter"], "initial": ["initial", "drop cap", "letter"],
    "capsule": ["capsule", "pill", "badge"], "bracket": ["bracket"], "lens": ["lens", "zoom", "focus"],
    "shutter": ["shutter", "camera"], "flipboard": ["flip board", "split flap", "airport", "departure"],
    "reflect": ["reflection", "mirror"], "echo": ["echo", "repeat"], "radiance": ["glow", "radiant", "light"],
    "lumen": ["light", "glow"], "maskedLight": ["light", "reveal", "glow"], "particleCoalesce": ["particles"],
    "rippleWave": ["ripple", "wave", "water"], "tidalInk": ["ink", "water", "wave"], "signalWave": ["signal", "wave"],
    "keyphrase": ["key phrase", "highlight"], "matchword": ["word", "match"], "switchword": ["word swap"],
    "focusMix": ["focus", "blur"], "characterReel": ["slot machine", "letters roll"],
    "printRegister": ["print", "misregistration", "retro"], "hatchEngrave": ["engraving", "hatching", "etched"],
    "imprintPress": ["press", "letterpress", "imprint"], "perspectivePlane": ["3d", "perspective"],
    "glyphTorsion": ["twist", "3d"], "glyphPivot": ["rotate", "pivot"], "depthCast": ["3d", "shadow", "depth"],
    "elasticWarp": ["elastic", "stretch"], "weightMorph": ["morph", "weight"], "widthBloom": ["morph", "width"],
    "sdfMorph": ["morph"], "contourMorph": ["morph", "outline"], "contourTrace": ["outline", "trace", "draw on"],
    "spectralInk": ["spectrum", "rainbow", "ink"], "art27": ["art"], "art30": ["art"], "art33": ["art"],
    "basic24": ["basic", "simple"], "clean14": ["clean", "simple"], "lower22": ["lower third", "name"],
    "editorialblock": ["block", "editorial"], "framemark": ["frame", "corners"], "ribbon": ["ribbon", "banner"],
    "rails": ["rails", "lines"], "chisel": ["chisel", "carved"], "pastel": ["pastel", "soft"],
}
SCENE_ACTOR_TAGS = {"keycaps": ["keyboard", "keys", "keycap"], "route": ["arrow", "path", "pointer"],
                    "circle": ["circle"], "ring": ["circle", "ring"], "pin": ["pin", "pointer"],
                    "line": ["line", "lines"], "rect": ["box", "panel"], "roundRect": ["rounded box", "panel"]}

STOP = set("a an and the of for with to in on by from at as is it its or into over under your you this that"
           " text title titles style is are be".split())


def color_names(rgb, alpha=1.0):
    """Plain colour words for one colour, the way a person would describe it."""
    r, g, b = (c / 255.0 for c in rgb[:3])
    if alpha < 0.25:
        return []
    h, s, v = colorsys.rgb_to_hsv(r, g, b)
    h *= 360
    if v < 0.16:
        return ["black"]
    if s < 0.14:
        if v > 0.9:
            return ["white"]
        if v < 0.35:
            return ["black", "dark grey"] if v < 0.25 else ["dark grey", "grey"]
        return ["grey", "silver"] if v > 0.6 else ["grey"]
    if s < 0.3 and v > 0.82 and 25 <= h <= 70:
        return ["cream", "ivory", "beige", "pale yellow"]
    if h < 12 or h >= 345:
        if s < 0.55 and v > 0.75:
            return ["pink"]
        return ["red", "maroon"] if v < 0.45 else ["red"]
    if h < 38:
        if v < 0.62:
            return ["brown"]
        if s < 0.55:
            return ["sand", "tan", "beige"] if v > 0.75 else ["brown", "tan"]
        return ["orange"] if h < 30 else ["orange", "amber"]
    if h < 52:
        if v < 0.6:
            return ["brown", "bronze"]
        if s < 0.62:
            return ["gold", "golden", "sand"]
        return ["gold", "golden", "yellow", "amber"]
    if h < 68:
        return ["olive"] if v < 0.55 else ["yellow"]
    if h < 160:
        if v < 0.45:
            return ["dark green", "green"]
        return ["green", "lime"] if h < 100 and s > 0.6 else ["green"]
    if h < 195:
        return ["teal", "aqua", "turquoise"] if s < 0.7 or v < 0.75 else ["cyan", "aqua", "turquoise"]
    if h < 250:
        if v < 0.42:
            return ["navy", "dark blue", "blue"]
        return ["light blue", "blue", "sky blue"] if s < 0.5 else ["blue"]
    if h < 290:
        return ["purple", "violet"] if s > 0.35 else ["lavender", "purple"]
    return ["pink", "magenta"] if v > 0.6 else ["magenta", "purple"]


WARM = {"red", "orange", "amber", "gold", "golden", "yellow", "brown", "bronze", "sand", "tan", "beige", "cream", "maroon"}
COOL = {"blue", "navy", "cyan", "teal", "aqua", "turquoise", "light blue", "sky blue", "purple", "violet", "green"}
NEUTRAL = {"black", "white", "grey", "dark grey", "silver"}


def parse_hex(text):
    t = text.strip().lstrip("#")
    if len(t) == 8:  # Qt's #AARRGGBB
        return [int(t[2:4], 16), int(t[4:6], 16), int(t[6:8], 16)], int(t[0:2], 16) / 255.0
    if len(t) == 6:
        return [int(t[0:2], 16), int(t[2:4], 16), int(t[4:6], 16)], 1.0
    return None, 0


def paint_colors(paint):
    out = []
    if not isinstance(paint, dict):
        return out
    if isinstance(paint.get("color"), str):
        out.append(paint["color"])
    for stop in paint.get("stops", []) or []:
        if isinstance(stop, dict) and isinstance(stop.get("color"), str):
            out.append(stop["color"])
    return out


def is_rgb(value):
    return isinstance(value, list) and len(value) in (3, 4) and all(isinstance(x, (int, float)) for x in value)


def ordered_unique(items):
    seen, out = set(), []
    for i in items:
        i = i.strip().lower()
        if i and i not in seen:
            seen.add(i)
            out.append(i)
    return out


def palette_tags(colors):
    """colors: list of (rgb, alpha, weight). Returns colour words plus warm/cool/dark/colorful words."""
    names, hues = [], set()
    for rgb, alpha, _w in sorted(colors, key=lambda c: -c[2]):
        n = color_names(rgb, alpha)
        names += n
        if n and n[0] not in NEUTRAL:
            hues.add(n[0])
    tags = ordered_unique(names)
    base = set(tags)
    if base and base <= NEUTRAL:
        tags += ["monochrome", "black and white"] if {"black", "white"} <= base else ["monochrome"]
    if len(hues) >= 3:
        tags += ["colorful", "colourful", "multicolor"]
    if base & WARM and not base & COOL:
        tags.append("warm")
    if base & COOL and not base & WARM:
        tags.append("cool")
    if "grey" in tags:
        tags.append("gray")
    if "dark grey" in tags:
        tags.append("dark gray")
    if "colorful" not in tags and ("gold" in base or "golden" in base) and ("black" in base or "brown" in base):
        tags.append("rich")
    return tags


def font_tags(family, weight=400, upper=False, italic=False):
    tags = list(FONT_LOOKS.get(family, []))
    if family and family not in FONT_LOOKS:
        tags.append("sans")
    if weight >= 800:
        tags += ["heavy", "bold", "black weight", "thick"]
    elif weight >= 650:
        tags += ["bold"]
    elif weight and weight <= 300:
        tags += ["thin", "light"]
    if upper:
        tags += ["uppercase", "caps", "capitals"]
    if italic:
        tags.append("italic")
    return tags


def mood_tags(tags):
    t = set(tags)
    out = []
    if {"heavy", "uppercase"} <= t or "impact" in t or "condensed" in t and "heavy" in t:
        out += ["bold", "loud", "strong", "energetic"]
    if t & {"serif", "didone"} and t & {"gold", "cream", "ivory", "black", "white", "golden"} and "heavy" not in t:
        out += ["classic", "refined"]
    if t & {"rounded", "bubbly", "comic"}:
        out += ["fun", "friendly", "playful"]
    if t & {"mono", "monospace"}:
        out += ["technical", "code", "computer"]
    if "thin" in t or ("monochrome" in t and "heavy" not in t):
        out += ["minimal", "calm", "subtle"]
    if "neon" in t and t & {"black", "navy", "dark grey", "purple"}:
        out += ["night", "moody"]
    # Looks western: sturdy slab or poster type in sand, brown, gold or orange (wanted posters, saloon signs).
    if t & {"slab", "slab serif", "poster"} and t & {"brown", "bronze", "tan"} and t & {"gold", "golden", "yellow", "orange", "amber", "cream"}:
        out += ["western", "cowboy", "wild west", "rustic", "saloon"]
    return out


def words(text):
    return [w for w in re.findall(r"[a-z0-9]+", text.lower()) if w not in STOP and len(w) > 1]


def pick_category(raw, name, description, default):
    hay = f"{name} {description}".lower()
    for cat, pattern in CATEGORY_WORDS:
        if re.search(pattern, hay):
            return cat
    return CATEGORY_MAP.get(raw, default)


def finish(category, tags, raw):
    tags = list(tags) + CATEGORY_TAGS.get(category, []) + RAW_TAGS.get(raw, [])
    if "western" in tags:
        tags += CATEGORY_TAGS["western"]
    return ordered_unique(tags)[:48]


def style_entry(doc):
    s = doc.get("style", {})
    colors = []
    weights = {"fill": 3, "stroke": 2, "glow": 2, "extrude": 2, "shadow": 0}
    kinds = []
    for layer in s.get("layers", []) or []:
        kind = layer.get("kind", "")
        kinds.append(kind)
        if kind == "shadow":
            continue
        for c in paint_colors(layer.get("paint")):
            rgb, a = parse_hex(c)
            if rgb:
                colors.append((rgb, a * float(layer.get("opacity", 1) or 1), weights.get(kind, 1)))
    if s.get("boxEnabled") and isinstance(s.get("boxColor"), str):
        rgb, a = parse_hex(s["boxColor"])
        if rgb:
            colors.append((rgb, a, 2.5))
    tags = palette_tags(colors)
    tags += font_tags(s.get("fontFamily", ""), int(s.get("fontWeight", 400) or 400),
                      s.get("textCase") == "upper", bool(s.get("italic")))
    if s.get("boxEnabled"):
        tags += ["box", "background", "card", "label"]
    if "stroke" in kinds:
        tags += ["outline", "outlined", "stroke"]
    if "glow" in kinds:
        tags += ["glow", "glowing"]
        # A bright, saturated glow reads as neon; a dark one is only a soft halo.
        for layer in s.get("layers", []) or []:
            if layer.get("kind") != "glow":
                continue
            for c in paint_colors(layer.get("paint")):
                rgb, _a = parse_hex(c)
                if rgb:
                    _h, sat, val = colorsys.rgb_to_hsv(*(x / 255.0 for x in rgb))
                    if sat > 0.5 and val > 0.6 and float(layer.get("opacity", 1) or 1) >= 0.4 and "neon" not in tags:
                        tags += ["neon", "bright glow"]
    if "extrude" in kinds:
        tags += ["3d", "extruded"]
    if any((l.get("paint") or {}).get("kind") == "gradient" for l in s.get("layers", []) or []):
        tags.append("gradient")
    anim = s.get("animation", {}) or {}
    for slot in ("in", "out", "loop"):
        p = (anim.get(slot) or {}).get("preset", "")
        if p.startswith("dafin.v3.anim."):
            tags += p.split(".")[-1].split("-")
        else:
            tags += MOTION_TAGS.get(p, [])
    if (anim.get("loop") or {}).get("preset"):
        tags += ["looping", "animated"]
    if doc.get("kind") == "caption":
        tags += ["caption", "subtitle"]
    if doc.get("effects"):
        tags += ["sparkle", "sparkles", "effects"]
    tags += mood_tags(tags)
    raw = doc.get("category", "")
    tags += [raw.replace("-", " ")] if raw and not raw.startswith("v") else []
    cat = pick_category(raw, doc.get("label", ""), doc.get("description", ""), "basic")
    # Looking western only adds search tags; the Western category is for titles made as western.
    if "neon" in tags and cat in ("basic", "animated"):
        cat = "neon"
    return cat, finish(cat, tags, raw)


def scene_entry(doc):
    colors = []
    palette = doc.get("palette") or {}
    for key, val in palette.items():
        if is_rgb(val):
            a = val[3] / 255.0 if len(val) > 3 else 1.0
            weight = 0.5 if key.upper() in ("BG", "FAINT", "FAINT2", "MUTED", "SOFT") else 1.5
            colors.append((val, a, weight))
    actor_kinds, effects, fonts_used = [], [], []

    def walk(node):
        if isinstance(node, dict):
            k = node.get("type") or node.get("kind")
            if isinstance(k, str):
                actor_kinds.append(k)
            if is_rgb(node.get("color")):
                c = node["color"]
                colors.append((c, (c[3] / 255.0) if len(c) > 3 else 1.0, 2))
            e = node.get("effect")
            if isinstance(e, dict) and isinstance(e.get("type"), str):
                effects.append(e["type"])
            for v in node.values():
                walk(v)
        elif isinstance(node, list):
            for v in node:
                walk(v)

    walk(doc.get("actors", []))
    for f in (doc.get("fonts") or {}).values():
        if not isinstance(f, dict):
            continue
        family = f.get("family")
        if not family:
            stem = Path(f.get("file", "")).stem
            family = next((fam for pre, fam in FONT_FILES if stem.startswith(pre)), "")
        weight = int(f.get("weight", 0) or 0)
        if not weight:
            stem = f.get("file", "")
            weight = 900 if "Black" in stem else 800 if "ExtraBold" in stem else 700 if "Bold" in stem and "Semi" not in stem \
                else 600 if "SemiBold" in stem else 300 if "Light" in stem else 400
        fonts_used.append((family, weight))
    tags = palette_tags(colors)
    heaviest = max((w for _, w in fonts_used), default=400)
    for family, weight in fonts_used:
        tags += font_tags(family, weight if weight == heaviest else 400)
    for k in actor_kinds:
        tags += SCENE_ACTOR_TAGS.get(k, [])
    for e in effects:
        tags += SCENE_HINTS.get(e, []) + [w for w in re.sub(r"([a-z])([A-Z])", r"\1 \2", e).lower().split() if len(w) > 2]
    params = {p.get("id", "") for p in doc.get("params", [])}
    if params & {"name", "role"}:
        tags += ["name", "role", "job title"]
    if params & {"item1", "itemCount"}:
        tags += ["list", "items"]
    if params & {"date"}:
        tags += ["date"]
    if params & {"currentStep", "totalSteps", "step"}:
        tags += ["step", "steps", "progress"]
    if params & {"answer"}:
        tags += ["question", "answer", "faq"]
    if "9:16" in (doc.get("tags") or []):
        tags += ["vertical", "portrait", "9:16", "shorts", "reels"]
    for t in doc.get("tags") or []:
        if t in ("macos", "macos_only"):
            tags += ["mac", "macos", "apple"]
        elif t in ("windows", "windows_only"):
            tags += ["windows", "pc"]
    tags += mood_tags(tags)
    tags += ["animated", "scene"]
    raw = doc.get("category", "")
    label = doc.get("label", "")
    tags += words(label)
    cat = pick_category(raw, label, "", "animated")
    if raw == "Keyboard Shortcuts":
        cat = "shortcuts"
    elif raw == "Library":  # abstract names: decide by what the scene is for
        e = set(effects)
        if e & {"nameplate"}:
            cat = "lower-thirds"
        elif e & {"pricepoint", "discount", "share"}:
            cat = "social"
        elif e & {"credit"}:
            cat = "credits"
        elif e & {"ratio", "delta", "total", "duration", "convert", "compare", "progress", "milestone", "countdown"}:
            cat = "business"
        elif e & {"pullquote", "footnote", "sidenote", "dateline", "dropcap", "section", "redact", "cutline", "dualcaption"}:
            cat = "editorial"
        elif e & {"checklist", "focuslist", "pinpoint", "signpost", "waypoint", "bracket", "trail", "keyphrase", "underscore"}:
            cat = "tutorial"
    elif raw in ("Creative", "Favourites"):
        e = set(effects)
        if e & {"halftone", "oldtexture", "stamp", "film03"}:
            cat = "retro"
        elif e & {"lower22"}:
            cat = "lower-thirds"
        elif e & {"discount", "rating"}:
            cat = "social"
        elif e & {"basic24", "clean14"}:
            cat = "basic"
        elif e & {"datecard", "tally"}:
            cat = "business"
    return cat, finish(cat, tags, raw)


def pack_ids():
    src = PACKS_CPP.read_text(encoding="utf-8")
    body = src[src.index("QList<TextPreset> buildPresets()"):src.index("const QList<TextPreset> &textPresets()")]
    return re.findall(r'add\("([^"]+)"', body)


def generated():
    """Every built-in title's id -> (category, tags, label)."""
    out = {}
    for pid in pack_ids():
        cat, tags = PACKS.get(pid, ("basic", []))
        out[pid] = (cat, finish(cat, tags + mood_tags(tags), ""), pid)
    for path in sorted(STYLES.glob("*.json")):
        doc = json.loads(path.read_text(encoding="utf-8"))
        cat, tags = style_entry(doc)
        out[doc["id"]] = (cat, tags, doc.get("label", ""))
    for path in sorted(SCENES.glob("*.scene.json")):
        doc = json.loads(path.read_text(encoding="utf-8"))
        cat, tags = scene_entry(doc)
        out[doc["id"]] = (cat, tags, doc.get("label", ""))
    return out


def dump(index):
    """One title per line, so a review diff shows exactly what changed."""
    lines = ["{",
             f'  "format": {json.dumps(index["format"])},',
             f'  "version": {index["version"]},',
             '  "categories": [']
    cats = index["categories"]
    for i, c in enumerate(cats):
        lines.append("    " + json.dumps(c, ensure_ascii=False) + ("," if i + 1 < len(cats) else ""))
    lines.append("  ],")
    lines.append('  "categoryMap": ' + json.dumps(index["categoryMap"], ensure_ascii=False, sort_keys=True) + ",")
    lines.append('  "titles": {')
    titles = index["titles"]
    keys = list(titles)
    for i, k in enumerate(keys):
        lines.append(f"    {json.dumps(k)}: " + json.dumps(titles[k], ensure_ascii=False) + ("," if i + 1 < len(keys) else ""))
    lines.append("  }")
    lines.append("}")
    return "\n".join(lines) + "\n"


def main(argv):
    rebuild = "--rebuild" in argv
    check = "--check" in argv
    current = json.loads(INDEX.read_text(encoding="utf-8")) if INDEX.exists() else {}
    old = current.get("titles", {})
    gen = generated()
    if check:
        missing = [k for k in gen if k not in old]
        bad = [k for k, v in old.items() if v.get("category") not in CATEGORY_IDS]
        for k in missing:
            print(f"no index entry: {k}")
        for k in bad:
            print(f"unknown category for {k}: {old[k].get('category')}")
        return 1 if missing or bad else 0
    titles = {}
    added = 0
    for k, (cat, tags, _label) in gen.items():
        if k in old and (not rebuild or old[k].get("keep")):
            titles[k] = old[k]
        else:
            titles[k] = {"category": cat, "tags": tags}
            added += k not in old
    for k, v in old.items():  # entries for titles no longer bundled are kept (installed copies may use them)
        titles.setdefault(k, v)
    index = {"format": "dafin.title-index", "version": 1,
             "categories": [{"id": c, "name": n} for c, n in CATEGORIES],
             "categoryMap": CATEGORY_MAP, "titles": titles}
    INDEX.write_text(dump(index), encoding="utf-8")
    counts = {}
    for v in titles.values():
        counts[v["category"]] = counts.get(v["category"], 0) + 1
    print(f"{len(titles)} titles ({added} new) -> {INDEX.relative_to(ROOT)}")
    print(", ".join(f"{n} {counts.get(c, 0)}" for c, n in CATEGORIES))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
