"""draft1x: the Stage 54–67 library titles (DESIGN_DRAFT, creator verdict PASS_EXTERNAL_MP4), the
favourite Filmora styles, the Stage 70–72 smart highlights and the Stage 73–76 creative titles.

Each title's frozen renderer is kept verbatim in drafts/d<asset>.py; this module only runs it. A
scene names the renderer by its effect type, gives it the two editable strings (the actor's text
and the effect's "secondary") and the exact font files by sha256. A string equal to the script's
default is passed as None, as the script's own command line does, so the default scene is the
approved MP4 frame for frame. Scripts that froze their hold (the 17 written after Stage 60) froze
it on the first hold frame; draw() does the same, so a hold is one still frame here too.
"""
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


class Draft1x:
    def __init__(self, sc, find_font):
        self.sc = sc
        self.items = []
        for a in sc.actors:
            e = a.get('effect') or {}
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
