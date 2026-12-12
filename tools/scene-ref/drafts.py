"""draft1x: the Stage 54–67 library titles (DESIGN_DRAFT, creator verdict PASS_EXTERNAL_MP4), the
favourite Filmora styles, the Stage 70–72 smart highlights and the Stage 73–76 creative titles.

Each title's frozen renderer is kept verbatim in drafts/d<asset>.py; this module only runs it. A
scene names the renderer by its effect type, gives it the two editable strings (the actor's text
and the effect's "secondary") and the exact font files by sha256. A string equal to the script's
default is passed as None, as the script's own command line does, so the default scene is the
approved MP4 frame for frame. Scripts that froze their hold (the 17 written after Stage 60) froze
it on the first hold frame; draw() does the same, so a hold is one still frame here too.
"""
import ast
import importlib.util
import os
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

import scene_core as core

HERE = Path(__file__).resolve().parent

# effect type -> asset id (drafts/d<asset>.py)
KINDS = {
    'milestone': '54B', 'keyphrase': '55A', 'linebreak': '55B', 'waypoint': '56A', 'pullquote': '56B',
    'pinpoint': '56D', 'switchword': '57A', 'nameplate': '57B', 'checklist': '57C', 'section': '57D',
    'dualcaption': '57E', 'sidenote': '57F', 'redact': '58A', 'progress': '58B', 'focal': '58C',
    'credit': '58D', 'pricepoint': '58E', 'bracket': '58F', 'horizon': '59A', 'echo': '59C',
    'dateline': '59D', 'capsule': '59E', 'dropcap': '59F', 'interpose': '60A', 'reanchor': '60C',
    'between': '60D', 'gloss': '61A', 'signpost': '61B', 'parallel': '61C', 'cutline': '61D',
    'focuslist': '61E', 'compose': '62A', 'lumen': '62B', 'stack': '62C', 'footnote': '62D',
    'baseline': '63A', 'underscore': '63B', 'ratio': '63C', 'shutter': '63D', 'delta': '64A',
    'compare': '64B', 'duration': '64C', 'share': '64D', 'turn': '65A', 'wash': '65B', 'total': '65C',
    'labelshift': '65D', 'relay': '66A', 'radiance': '66B', 'countdown': '66C', 'rulefit': '66D',
    'matchword': '67A', 'revision': '67B', 'convert': '67C', 'trail': '67D',
}
# The creator's favourite Filmora styles, rebuilt from their thumbnails (RECONSTRUCTED_APPROX):
# static, render(font_bytes, text) -> (RGBA image, metrics).
FAVOURITES = {'art30': '68_Art30', 'art27': '68_Art27', 'art33': '68_Art33'}
# Stage 69: one shared script (drafts/69/render.py) that picks its title by its folder name, with
# the measured graphic geometry in drafts/<ID>_v1/inputs/. Scene(font, sha, text, sub).frame(n).
STAGE69 = {'film03': '69A_FILM_FRAME_03', 'clean14': '69B_CLEAN_TITLE_14', 'lower22': '69C_LOWER_THIRDS_22',
           'basic24': '69D_BASIC_FONT_24', 'oldtexture': '69E_OLD_TEXTURE'}


# Stages 70–72 (smart highlights) and 73–76 (creative titles): one shared script per stage, the
# asset's own config beside it (drafts/<asset>/config.json for 70–72, inputs/settings.json for
# 73–76). effect type -> (asset folder, script folder).
STAGE7X = {
    'naturalmarker': ('70A_NATURAL_MARKER_v2', '70'), 'editorialblock': ('70B_EDITORIAL_BLOCK_v2', '70'),
    'brushswipe': ('70C_BRUSH_SWIPE_v2', '70'), 'kineticemphasis': ('70D_KINETIC_EMPHASIS_v2', '70'),
    'handunderline': ('70E_HAND_DRAWN_UNDERLINE_v2', '70'), 'doublemarker': ('70F_DOUBLE_MARKER_v2', '70'),
    'chisel': ('71A_CHISEL_v1', '71'), 'rise': ('71B_RISE_v1', '71'), 'framemark': ('71C_FRAME_v1', '71'),
    'swell': ('71D_SWELL_v1', '71'), 'hatch': ('71E_HATCH_v1', '71'), 'rails': ('71F_RAILS_v1', '71'),
    'dryink': ('72A_DRY_INK_v1', '72'), 'watercolor': ('72B_WATERCOLOR_v1', '72'), 'ribbon': ('72C_RIBBON_v1', '72'),
    'pastel': ('72D_PASTEL_v1', '72'), 'inkbleed': ('72E_INK_BLEED_v1', '72'),
    'highlighterpen': ('72F_HIGHLIGHTER_PEN_v1', '72'),
    'crossline': ('73A_CROSSLINE_v1', '73'), 'initial': ('73B_INITIAL_v2', '73B'), 'cast': ('73C_CAST_v1', '73'),
    'datecard': ('73D_DATECARD_v1', '73'),
    'inkset': ('74A_INKSET_v1', '74'), 'flipboard': ('74B_FLIPBOARD_v1', '74'), 'tally': ('74C_TALLY_v1', '74'),
    'trackset': ('74D_TRACKSET_v1', '74'),
    'stamp': ('75A_STAMP_v1', '75'), 'punctuate': ('75B_PUNCTUATE_v1', '75'), 'balance': ('75C_BALANCE_v1', '75'),
    'lens': ('75D_LENS_v1', '75'),
    'halftone': ('76A_HALFTONE_v1', '76'), 'reflect': ('76B_REFLECT_v1', '76'), 'discount': ('76C_DISCOUNT_v1', '76'),
    'rating': ('76D_RATING_v1', '76'),
}
# The 73–76 settings a scene may set besides its text and "secondary" (strings, as on their command
# lines; numbers are converted the way each script's argparse did).
STAGE7X_ARGS = {'date': str, 'previous': str, 'count': int, 'total': int, 'mark': str, 'value': float,
                'limit': float, 'original': str, 'sale': str, 'rating': str}


# Stages 77–88 (creative, Christmas, Orthodox and Romanian titles): effect type -> (asset, script
# folder under drafts/). Each script is kept verbatim; Stage77_88 below calls it the way its own
# encoder loop did (same hold, same frame times), with the scene's text in place of the defaults.
STAGE8X = {
    'nowplaying': ('77A_NOW_PLAYING_v1', '77'),
    'bookend': ('78A_BOOKEND_v1', '78'), 'silk': ('78B_SILK_v1', '78'), 'dial': ('78C_DIAL_v1', '78'),
    'beacon': ('80A_BEACON_v1', '80'), 'foldline': ('80B_FOLDLINE_v2', '80B'),
    'stackmark': ('80C_STACKMARK_v1', '80'), 'orbit': ('80D_ORBIT_v1', '80'),
    'gateway': ('81A', '81'), 'shear': ('81B', '81'), 'segment': ('81C', '81'),
    'evergreen': ('82A_EVERGREEN_v1', '82'), 'frost': ('82B_FROST_v1', '82'),
    'giftwrap': ('82C_GIFTWRAP_v1', '82'), 'nativitystar': ('82D_NATIVITY_STAR_v1', '82'),
    'aurum': ('83A_AURUM_v1', '83'), 'rubric': ('83B_RUBRIC_v1', '83'), 'kandela': ('83C_KANDELA_v1', '83'),
    'pecete': ('84A', '84'), 'chenar': ('84B', '84'), 'trilob': ('84C', '84'), 'psalm': ('84D', '84'),
    'vecernie': ('86A_VECERNIE_v3', '86'), 'pascha': ('86B_PASCHA_v3', '86'),
    'datina': ('87A', '87A'), 'tricolor': ('87B', '87B'), 'unire': ('87C', '87C'), 'lut': ('88C', '88C'),
}


def regex_fallback():
    """77A imports `regex` only for regex.findall(r'\\X', s) (grapheme clusters, to shorten a long
    artist name). Without the package, a base character plus its combining marks, ZWJ sequences and
    variation selectors stands in; the default text never reaches that code."""
    import sys
    try:
        import regex  # noqa: F401
        return
    except ImportError:
        pass
    import unicodedata

    def findall(pattern, s):
        assert pattern == r'\X'
        out = []
        for ch in s:
            if out and (unicodedata.combining(ch) or ch in '‍︎️' or out[-1].endswith('‍')):
                out[-1] += ch
            else:
                out.append(ch)
        return out
    sys.modules['regex'] = type(sys)('regex')
    sys.modules['regex'].findall = findall


def run_script(path, as_file, name):
    """Execute a verbatim script as a module whose __file__ (and so its ROOT) is `as_file`."""
    m = type(os)(name)
    m.__file__ = str(as_file)
    exec(compile(Path(path).read_text(), m.__file__, 'exec'), m.__dict__)
    return m


def scene_font_dir(sc, find_font):
    """A folder with the scene's fonts under their own file names (the scripts open them by name).
    A missing optional font (Kogaion) is left out; Stage77_88 then uses its fallback."""
    d = Path(tempfile.mkdtemp(prefix='dafin-draft-fonts-'))
    for spec in sc.raw['fonts'].values():
        p = find_font(spec['file'], spec['sha256'])
        if p and not (d / spec['file']).exists():
            os.symlink(p, d / spec['file'])
    return d


class Stage77_88:
    def __init__(self, sc, a, e, find_font):
        import json
        self.kind = e['type']
        asset, stage = STAGE8X[self.kind]
        env = a.get('_env') or {}
        val = lambda k: core.format_text(str(e[k]), env) if k in e else None
        text, sec = a['text'], val('secondary')
        fd = scene_font_dir(sc, find_font)
        os.environ['DAFIN_FONT_DIR'] = str(fd)
        src = HERE / 'drafts' / stage / 'render.py'
        self.hold = None  # (from, to, time drawn instead)
        if stage == '77':
            regex_fallback()
            m = run_script(src, HERE / 'drafts' / asset / 'render' / 'render.py', 'draft77')
            c = json.loads((HERE / 'drafts' / asset / 'inputs' / 'settings.json').read_text())
            c.update(song=text, artist=sec, duration=float(val('length')), start_offset=float(val('start')))
            r = m.Renderer(c, fd)
            self.render = r.frame
        elif stage in ('78', '80', '80B'):
            m = run_script(src, HERE / 'drafts' / asset / 'render' / 'render.py', f'draft{asset}')
            m.S['secondary'] = sec
            value = float(val('value')) if self.kind == 'dial' else val('second')
            self.render = lambda t: m.frame(t, text, value)[0]
            # main(): the hold repeats the frame drawn at its first hold time
            self.hold = (m.ENTRY_END, 6 - m.EXIT_LENGTH - 1e-9, next(n for n in range(150) if m.ENTRY_END <= n / 25) / 25)
        elif stage == '81':
            m = run_script(src, src, 'draft81')
            c = m.DEFAULTS[asset].copy()
            c.update(title=text, subtitle=sec)
            if self.kind == 'segment':
                c['value'] = float(val('value'))
                if not 0 <= c['value'] <= 100:
                    raise ValueError('value must be 0..100')
            paths = m.fonts(fd)
            self.render = lambda t: m.FRAMERS[asset](int(round(t * 25)), c, paths)
        elif stage in ('82', '83'):
            m = run_script(src, HERE / 'drafts' / asset / 'render' / 'render.py', f'draft{asset}')
            c = json.loads((HERE / 'drafts' / asset / 'settings.json').read_text())
            c.update(title=text, subtitle=sec)
            if self.kind == 'rubric':
                c['caption'] = val('caption')
            from PIL import Image

            def render(t):
                full = Image.new('RGBA', (1920, 1080))
                full.paste(m.frame(c, t, 6.0), (160, 140))
                return full
            self.render = render
        elif stage == '84':
            m = run_script(src, src, 'draft84')
            c = m.SETTINGS[asset].copy()
            c.update(title=text, subtitle=sec)
            font = str(fd / sc.raw['fonts']['main']['file'])
            self.render = lambda t: m.frame(asset, c, font, t, 149 / 25)
        elif stage == '86':
            m = run_script(src, src, 'draft86')
            c = m.SPECS[asset].copy()
            c.update(title=text, subtitle=sec)
            fonts = sc.raw['fonts']
            title = fd / fonts['title']['file']
            if not title.exists():  # Kogaion is the user's own; without it, the fallback font
                title = fd / sc.raw['fonts'][fonts['title']['fallback']]['file']
            s = m.Scene(c, str(title), str(fd / fonts['subtitle']['file']), 'PASCHA' in asset)
            end = 149 / 25
            self.render = lambda t: s.frame(t, end)
            self.hold = (m.ENTRY, end - m.EXIT, 3.0)
        else:  # 87A, 87B, 87C, 88C: CONFIG is the asset's own
            m = run_script(src, src, f'draft{asset}')
            c = dict(m.CONFIG, title=text, subtitle=sec)
            # The script checks each font against its CONFIG sha256. The folder holds only files
            # already matched to the scene's own sha256; 87B/87C ship a newer Noto Sans build
            # (docs/scene-titles.md), so the check is answered from CONFIG for those names.
            m.sha = lambda p, c=c: next(f['sha256'] for f in c['fonts'] if f['file'] == Path(p).name)
            s = m.Scene(c, fd)
            end = 149 / 25
            self.render = lambda t: s.frame(t, end)
            self.hold = (m.ENTRY, end - m.EXIT, m.ENTRY)

    def __call__(self, t):
        if self.hold and self.hold[0] <= t <= self.hold[1]:
            t = self.hold[2]
        return self.render(t)


def load_highlights(stage):
    """drafts/70/render.py is the Stage 70 renderer and, unchanged, the base_renderer.py that the
    Stage 71 and 72 scripts import."""
    import sys
    base = sys.modules.get('base_renderer')
    if base is None:
        spec = importlib.util.spec_from_file_location('base_renderer', HERE / 'drafts' / '70' / 'render.py')
        base = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(base)
        sys.modules['base_renderer'] = base
    if stage == '70':
        return base
    name = f'highlights_{stage}'
    if name not in sys.modules:
        spec = importlib.util.spec_from_file_location(name, HERE / 'drafts' / stage / 'render_new.py')
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        sys.modules[name] = m
    return sys.modules[name]


def load_creative(asset, stage):
    """One instance of the Stage 73–76 script per asset: it reads ROOT/inputs/settings.json, with
    ROOT taken from its own path, at import."""
    src = HERE / 'drafts' / stage / 'render.py'
    m = type(os)(f'creative_{asset}')
    m.__file__ = str(HERE / 'drafts' / asset / 'render' / 'render.py')
    exec(compile(src.read_text(), m.__file__, 'exec'), m.__dict__)
    return m


def load_stage69(asset_id):
    import sys
    src = HERE / 'drafts' / '69' / 'render.py'
    if str(src.parent) not in sys.path:
        sys.path.insert(0, str(src.parent))  # its romanian.py
    m = type(sys)(f'stage69_{asset_id}')
    m.__file__ = str(HERE / 'drafts' / f'{asset_id}_v1' / 'render' / 'render.py')  # ROOT, and so ID, from here
    exec(compile(src.read_text(), m.__file__, 'exec'), m.__dict__)
    return m


def load_script(asset):
    import sys
    if str(HERE / 'drafts' / '69') not in sys.path:
        sys.path.insert(0, str(HERE / 'drafts' / '69'))  # romanian.py (Art 33 builds its Romanian glyphs with it)
    path = HERE / 'drafts' / f'd{asset}.py'
    spec = importlib.util.spec_from_file_location(f'draft_{asset}', path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    m.FREEZES = 'frozen=render' in path.read_text()
    return m


def font_dir(m, find):
    """A folder with the script's fonts under the names it opens; `find(name, sha)` -> path or None."""
    d = Path(tempfile.mkdtemp(prefix='dafin-draft-fonts-'))
    for name, sha in m.FONT_FILES.values():
        p = find(name, sha)
        if p:
            os.symlink(p, d / name)
    return d


# Stages 91–103 (the 2026-12-12 handoff): kind → asset folder under drafts/ (its render/render.py kept
# verbatim, the script's own CFG or SETTINGS on its first lines). Stage91_103 runs the script the way
# its own frame loop did, with the scene's texts in place of the defaults, at the design length 6 s.
STAGE9X = {
    'contratimp': '91B_Contratimp_v1', 'witchinghour': '92A_Witching_Hour_v2',
    'christmasevergreen': '92B_Christmas_Evergreen_v3', 'paschalvigil': '93C_Paschal_Vigil_v1',
    'annunciation': '94C_Lily_Annunciation_v1', 'quiethour': '95A_Quiet_Hour_v1',
    'breakingpoint': '95B_Breaking_Point_v1', 'fieldnotes': '95C_Field_Notes_v1',
    'faultline': '96A_Fault_Line_v1', 'monolith': '96B_Monolith_v1',
    'horizonfold': '97A_Horizon_Fold_v1', 'longexposure': '97B_Long_Exposure_v1',
    'chapterreel': '97C_Chapter_Reel_v1', 'silveretch': '98A_Silver_Etch_v1', 'imprint': '98B_Imprint_v1',
    'marginofmeaning': '98C_Margin_of_Meaning_v1', 'prismpassage': '99A_Prism_Passage_v1',
    'focalplanes': '99B_Focal_Planes_v1', 'ribboncut': '99C_Ribbon_Cut_v1',
    'undercurrent': '100A_Undercurrent_v1', 'counterform': '100C_Counterform_v1',
    'rakinglight': '101A_Raking_Light_v1', 'echoconvergence': '101B_Echo_Convergence_v1',
    'hingesequence': '101C_Hinge_Sequence_v1', 'sidelong': '102A_Sidelong_v1', 'redacted': '102B_Redacted_v1',
    'weighttransfer': '102C_Weight_Transfer_v1', 'irisgate': '103A_Iris_Gate_v1',
    'suspension': '103B_Suspension_v1', 'tessera': '103C_Tessera_v1',
}
# 96A and 96B: the recovered historical scripts draw their texts as literals and run their frame loop
# at import; the adapter executes the script up to that loop, with the literals swapped for the
# scene's texts and the font paths for the scene's files (the file itself stays verbatim).
STAGE96_TEXTS = {'faultline': ("'FAULT LINE'", "'DOCUMENTARY CHAPTER'"), 'monolith': ("'MONOLITH'", "'TRAILER TITLE'")}


class Stage91_103:
    def __init__(self, sc, a, e, find_font):
        self.kind = e['type']
        asset = STAGE9X[self.kind]
        env = a.get('_env') or {}
        val = lambda k: core.format_text(str(e[k]), env) if k in e else None
        text, sec = a['text'], val('secondary')
        fd = scene_font_dir(sc, find_font)
        src = HERE / 'drafts' / asset / 'render' / 'render.py'
        code = src.read_text()
        self.design = 6.0
        if self.kind in STAGE96_TEXTS:
            # the script's normalised time t = i/149 runs over the clip; the loop's frame i is t·25
            fonts = sc.raw['fonts']
            t0, s0 = STAGE96_TEXTS[self.kind]
            head = code[:code.index("\nout=os.path.join")]
            head = head.replace(t0, repr(text)).replace(s0, repr(sec or ''))
            m = type(os)(f'draft{asset}')
            m.__file__ = str(src)
            exec(compile(head, m.__file__, 'exec'), m.__dict__)
            m.fonts.update({k: str(find_font(fonts[k]['file'], fonts[k]['sha256'])) for k in fonts if k in m.fonts})
            self.render = lambda t: m.render_frame(t * 25)
            return
        if code.startswith('CFG='):  # 95, 97–103: Scene(title, secondary).render(t, duration)
            os.environ['DAFIN_FONT_DIR'] = str(fd)
            # a font the scene replaces (102C: Cantarell → Source Sans 3) is swapped in the CFG line
            for spec in sc.raw['fonts'].values():
                if 'replaces' in spec and spec['replaces'] in code:
                    cfg = ast.literal_eval(code.split('\n', 1)[0][4:])
                    code = code.replace(spec['replaces'], spec['file']).replace(cfg['font_hashes'][spec['replaces']], spec['sha256'])
            # the scene's colours (params) in place of the script's
            first, rest = code.split('\n', 1)
            cfg = ast.literal_eval(first[4:])
            for k in ('color', 'accent'):
                if e.get(k):
                    cfg[k] = list(core.parse_color(core.format_text(str(e[k]), env), {})[:3])
            code = 'CFG=' + repr(cfg) + '\n' + rest
            m = type(os)(f'draft{asset}')
            m.__file__ = str(src)
            exec(compile(code, m.__file__, 'exec'), m.__dict__)
            s = m.Scene(text, sec or '')
            self.render = lambda t: s.render(t, self.design)
            return
        if "SETTINGS = {'kind'" in code and 'BOX=' in code:  # 91B, 92A: one text, drawn in BOX
            spec = next(iter(sc.raw['fonts'].values()))
            os.environ['DAFIN_FONT'] = str(find_font(spec['file'], spec['sha256']))
            m = run_script(src, src, f'draft{asset}')
            actor = m.Actor(text)

            def render(t):
                full = Image.new('RGBA', (1920, 1080))
                full.paste(actor.frame(t, self.design), m.BOX[:2])
                return full
            self.render = render
            return
        # 92B, 93C, 94C: paper titles, Actor(title, secondary).frame(t, d) on the whole frame
        fonts = sc.raw['fonts']
        os.environ['DAFIN_FONT_PRIMARY'] = str(find_font(fonts['main']['file'], fonts['main']['sha256']))
        os.environ['DAFIN_FONT_SECONDARY'] = str(find_font(fonts['second']['file'], fonts['second']['sha256']))
        m = run_script(src, src, f'draft{asset}')
        actor = m.Actor(text, sec or '')
        self.render = lambda t: actor.frame(t, self.design)

    def __call__(self, t):
        return self.render(t)


class Draft1x:
    def __init__(self, sc, find_font):
        self.sc = sc
        self.items = []
        for a in sc.actors:
            e = a.get('effect') or {}
            if a['type'] == 'text' and e.get('type') in STAGE9X:
                self.items.append((Stage91_103(sc, a, e, find_font), None, {}))
                continue
            if a['type'] == 'text' and e.get('type') in STAGE8X:
                self.items.append((Stage77_88(sc, a, e, find_font), None, {}))
                continue
            if a['type'] == 'text' and e.get('type') in STAGE7X:
                self.items.append(self.stage7x(a, e, find_font))
                continue
            if a['type'] == 'text' and e.get('type') in STAGE69:
                self.items.append(self.stage69(a, e, find_font))
                continue
            if a['type'] == 'text' and e.get('type') in FAVOURITES:
                self.items.append(self.favourite(a, e, find_font))
                continue
            if a['type'] != 'text' or e.get('type') not in KINDS:
                continue
            m = load_script(KINDS[e['type']])
            text = a['text']
            sec = core.format_text(e['secondary'], a.get('_env') or {}) if 'secondary' in e else None
            text = None if text == m.DEFAULT_TEXT else text
            if sec is not None and sec == getattr(m, 'SECONDARY', None):
                sec = None
            fd = font_dir(m, find_font)
            if m.prepare.__code__.co_argcount == 3:
                render, geo = m.prepare(fd, text, sec)
            else:
                render, geo = m.prepare(fd, m.DEFAULT_TEXT if text is None else text)
            hold = None
            if m.FREEZES:
                ha, hb = geo['hold_seconds']
                n0 = next(n for n in range(m.N) if ha <= n / m.FPS)
                hold = (ha, hb, n0 / m.FPS)
            self.items.append((render, hold, {}))

    def favourite(self, a, e, find_font):
        m = load_script(FAVOURITES[e['type']])
        spec = self.sc.raw['fonts'][a['font']]
        data = Path(find_font(spec['file'], spec['sha256'])).read_bytes()
        im, _ = m.render(data, a['text'])
        return (lambda t: im), None, {}

    def stage7x(self, a, e, find_font):
        import json
        asset, stage = STAGE7X[e['type']]
        env = a.get('_env') or {}
        fonts = self.sc.raw['fonts']
        if stage in ('70', '71', '72'):
            m = load_highlights(stage)
            c = json.loads((HERE / 'drafts' / asset / 'config.json').read_text())
            if a['text'] != c['text']:  # as --text: the whole new text, highlighted in full
                c['text'] = a['text']
                c['selection_mode'] = 'all'
                c.pop('ranges', None)
            spec = fonts[a['font']]
            r = m.Renderer(c, Path(find_font(spec['file'], spec['sha256'])))
            first_hold = next(n for n in range(r.frames) if 3.4 <= n / 25)
            last = r.duration - .72

            def render(t):
                n = int(round(t * 25))
                if 3.4 <= n / 25 <= last:  # the script's encode loop repeats its first hold frame
                    n = first_hold
                return r.frame(n)
            return render, None, {}
        m = load_creative(asset, stage)
        d = Path(tempfile.mkdtemp(prefix='dafin-draft-fonts-'))
        for spec in fonts.values():
            p = find_font(spec['file'], spec['sha256'])
            if p:
                os.symlink(p, d / spec['file'])
        os.environ['DAFIN_FONT_DIR'] = str(d)
        if 'secondary' in e:
            m.S['secondary'] = core.format_text(e['secondary'], env)
        for k, conv in STAGE7X_ARGS.items():
            if k in e:
                m.S[k] = conv(core.format_text(str(e[k]), env))
        text = a['text']
        return (lambda t: m.frame(t, text)[0]), None, {}

    def stage69(self, a, e, find_font):
        m = load_stage69(STAGE69[e['type']])
        spec = self.sc.raw['fonts'][a['font']]
        data = Path(find_font(spec['file'], spec['sha256'])).read_bytes()
        sub = core.format_text(e['secondary'], a.get('_env') or {}) if 'secondary' in e else ''
        text = a['text']
        s = m.Scene(data, spec['sha256'], text, sub, any(c in m.TARGET for c in text + sub))
        cfg, cache = m.CFG, {}

        def render(t):
            # As the script's encode loop: 69E is one still (its frame 70); the others hold their
            # first hold frame through the hold (69C keeps drawing, it types).
            n = int(round(t * m.FPS))
            if m.ID == '69E_OLD_TEXTURE':
                n = 70
            elif m.ID != '69C_LOWER_THIRDS_22' and cfg['hold'][0] <= n <= cfg['hold'][1]:
                n = cfg['hold'][0]
            if n not in cache:
                cache.clear()
                cache[n] = s.frame(n)
            return cache[n]
        return render, None, {}

    def frame(self, t):
        if len(self.items) == 1 and isinstance(self.items[0][0], Stage77_88):
            # the script's own frame, byte for byte (its proof hashes the colour of transparent
            # pixels too, which compositing onto an empty canvas would zero)
            im = self.items[0][0](t)
            return im if isinstance(im, Image.Image) else Image.fromarray(np.asarray(im), 'RGBA')
        out = Image.new('RGBA', (self.sc.width, self.sc.height))
        for render, hold, cache in self.items:
            if hold and hold[0] <= t <= hold[1]:
                if 'f' not in cache:
                    cache['f'] = render(hold[2])
                im = cache['f']
            else:
                im = render(t)
            im = im if isinstance(im, Image.Image) else Image.fromarray(np.asarray(im), 'RGBA')
            out.alpha_composite(im)
        return out

    def draw(self, t, canvas=None):
        im = self.frame(t)
        if canvas is not None:
            return Image.alpha_composite(canvas.convert('RGBA'), im).convert('RGB')
        return im

    def draw_direct(self, canvas, t):
        """Into an RGB uint8 array, as the scripts' previews composite the frame over black."""
        im = Image.alpha_composite(Image.fromarray(canvas).convert('RGBA'), self.frame(t)).convert('RGB')
        canvas[:] = np.asarray(im)
