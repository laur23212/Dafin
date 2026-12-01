#!/usr/bin/env python3
"""Parity of the ported scenes with the approved scripts that made them, frame by frame, before
any encoding. Needs the scripts from the design archive (not in the repo):

  python3 -I test_parity.py --stage15 <.../Stage15_InstructionalTitles_Delta_v6.1.6/source> \
                            --stage14 <.../Stage14_TutorialUtility_Delta_v6.1.2/source> \
                            --stage03b <.../Stage03b_Alternative_LowerThird_Families_v1/source>

                            [--stage13 <folder with frozen_stage13_approved_renderer_reference.py>]
                            [--stage14 <.../Stage14_TutorialUtility_Delta_v6.1.2/source>]
                            [--stage13c <folder with render_stage13C_universal_shortcut.py>]
                            [--keycaps13 <Stage13_PracticalOverlays .../source> --keycaps13c <Stage13C .../source>]

Exit code 0 only if every compared frame is identical. Skips an example whose script is not given.
Always run (no archive needed): letterSpacing, the spaced 03b test scene against its golden frames
(tests/data/scene-titles/03b_LT_B_25_spaced, the frames tst_scenetitle compares the native with).
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import render  # noqa: E402
import scene_core as core  # noqa: E402


def load_module(path: Path, name: str):
    spec = importlib.util.spec_from_file_location(name, str(path))
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m  # Stage13C's dataclasses look their module up
    spec.loader.exec_module(m)
    return m


def diff(a, b):
    d = np.abs(a.astype(np.int16) - b.astype(np.int16))
    return int(d.max()), int((d > 0).sum())


def check_direct(name, draw, frames):
    """`draw(i)` = the original script's opaque frame i; the port's direct frame must equal it."""
    job = render.Job(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
    bad = []
    for i in frames:
        mx, n = diff(draw(i), job.direct_frame(i))
        if mx:
            bad.append({'frame': i, 'max': mx, 'pixels': n})
    return {'example': name, 'frames': len(frames), 'mismatched': bad}


def _compare(example, frame_fn, frames, params=None):
    sc = core.load_scene(HERE / 'scenes' / f'{example}.scene.json', params)
    job = render.Job(sc)
    bad = []
    for i in frames:
        mx, n = diff(frame_fn(i), job.direct_frame(i))
        if mx:
            bad.append({'frame': i, 'max': mx, 'pixels': n})
    return {'example': example + (f' {params}' if params else ''), 'frames': len(frames), 'mismatched': bad}


def check_anchors(src12: Path, src12b: Path, v4: Path, frames):
    """11_AnchorNote_v4, 12_A, 12_B (Stage12 source), 12B_C manual and blank (Stage12B source)."""
    res = []
    if v4:
        import tempfile
        text = v4.read_text(encoding='utf-8')
        text = text.replace("Path('/mnt/data/Dafin_Part6_Transfer_2026-11-22/Anchor_Note_v4_Static_Point')",
                            f"Path({tempfile.mkdtemp()!r})")
        ns = {'__name__': 'anchor_v4_original'}
        exec(compile(text, str(v4), 'exec'), ns)
        res.append(_compare('11_AnchorNote_v4', ns['render'], frames))
    if src12:
        m = load_module(src12 / 'render_stage12_anchor_family.py', 'stage12_original')
        res.append(_compare('12_A_Anchor_Bracket', lambda i: m.render(m.candidate_a, i), frames))
        res.append(_compare('12_B_Anchor_Measure', lambda i: m.render(m.candidate_b, i), frames))
    if src12b:
        m = load_module(src12b / 'render_stage12B_anchor_index_flexible.py', 'stage12b_original')
        manual = m.scene_for('manual', {'1': 'A', '2': 'B'})
        res.append(_compare('12B_C_Anchor_Index_Manual', lambda i: m.base.render(manual, i), frames))
        blank = m.scene_for('blank', {})  # the archived "blank" mode is the same scene with empty badges
        res.append(_compare('12B_C_Anchor_Index_Manual', lambda i: m.base.render(blank, i), frames, {'badge1': '', 'badge2': ''}))
    return res


def check_stage15(src: Path, frames):
    m = load_module(src / 'render_stage15.py', 'stage15_original')
    return [check_direct(name, lambda i, f=fn: m.frame(f, i / 25), frames)
            for name, fn in (('15_A_Step_Focus', m.scene_a), ('15_B_Definition_Card', m.scene_b), ('15_C_Pro_Tip', m.scene_c))]


def check_stage14(src: Path, frames):
    m = load_module(src / 'render_stage14.py', 'stage14_original')
    return [check_direct(name, lambda i, f=fn: m.frame(f, i / 25), frames)
            for name, fn in (('14_A_Menu_Path', m.scene_a), ('14_B_Setting_Change', m.scene_b))]


def check_stage13_scenes(src: Path, frames):
    b = load_module(src / 'frozen_stage13_approved_renderer_reference.py', 'stage13_scenes')
    return [check_direct(name, lambda i, f=fn: b.frame(f, i / 25), frames)
            for name, fn in (('13_A_Shortcut_Keys', b.scene_a), ('13_B_Source_Credit', b.scene_b),
                             ('13_C_Editorial_Checklist', b.scene_c))]


def check_stage13c(src: Path, frames):
    """Folder with render_stage13C_universal_shortcut.py and its original_render_stage13_v6_0_4_FROZEN_COPY.py."""
    m = load_module(src / 'render_stage13C_universal_shortcut.py', 'stage13c_original')
    out = []
    for case in ('U1_Universal_Horizontal_Copy', 'U2_Universal_Vertical_Paste', 'U3_Mac_Dual_Names_Force_Quit'):
        u = m.UniversalScene(case)
        out.append(check_direct('13C_' + case, lambda i, u=u: u.frame(i / 25), frames))
    return out


def check_layer(name, draw, frames):
    """Stage03b: `draw(t)` = the script's RGBA overlay layer; the port's alpha frame must equal it
    inside the overlay rectangle and be empty outside."""
    sc = core.load_scene(HERE / 'scenes' / f'{name}.scene.json')
    job = render.Job(sc)
    x, y, w, h = sc.raw['preview']['legacy']['overlayRect']
    fps = sc.design_fps
    bad = []
    for i in frames(fps):
        a = np.array(draw(i / fps))
        b = job.alpha_frame(i)
        outside = b.copy(); outside[y:y + h, x:x + w] = 0
        mx, n = diff(a, b[y:y + h, x:x + w])
        if mx or outside[:, :, 3].any():
            bad.append({'frame': i, 'max': mx, 'pixels': n, 'inkOutsideLayer': bool(outside[:, :, 3].any())})
    return {'example': name, 'frames': len(list(frames(fps))), 'mismatched': bad}


def safe_clip(m):
    """render_60fps.py / render_C_typography.py skip a text whose clip rectangle is empty."""
    orig = m.colored

    def colored(*args, **kw):
        clip = kw.get('clip')
        if clip and (clip[2] <= clip[0] or clip[3] <= clip[1]):
            return
        return orig(*args, **kw)
    m.colored = colored
    return m


def check_stage03b(src: Path, frames):
    m = load_module(src / 'render.py', 'stage03b_original')
    m60 = safe_clip(load_module(src / 'render.py', 'stage03b_60fps'))
    d = m.D['16x9']
    return [check_layer('03b_LT_A_25', lambda t: m.design_a(d, t), frames),
            check_layer('03b_LT_B_25', lambda t: m.design_b(d, t), frames),
            check_layer('03b_LT_A_60', lambda t: m60.design_a(d, t), frames),
            check_layer('03b_LT_B_60', lambda t: m60.design_b(d, t), frames)]


def check_stage03b_crev(src: Path, frames):
    """Folder with C_25fps_refined_source.py (the C revision's choreography); the font revision
    swaps in Noto Sans Display SemiCondensed ExtraBold/Medium and Noto Sans Display Medium."""
    m = safe_clip(load_module(src / 'C_25fps_refined_source.py', 'stage03b_c_rev'))
    noto = '/usr/share/fonts/truetype/noto/'
    m.F.update({'bold': noto + 'NotoSansDisplay-SemiCondensedExtraBold.ttf',
                'regular': noto + 'NotoSansDisplay-SemiCondensedMedium.ttf', 'medium': noto + 'NotoSansDisplay-Medium.ttf'})
    d = m.D['16x9']
    return [check_layer(n, lambda t: m.design_c(d, t), frames) for n in ('03b_LT_C_25_REV', '03b_LT_C_60_REV')]


def plate_adapter(script: Path, name: str):
    """Part5 Stage05/06 read a photo plate (Dafin_clean_source_check.png) that is not in the
    archives. TEST-ONLY adapter: the script is loaded with a generated plate instead; both sides
    then draw over the same base."""
    import tempfile
    from PIL import Image
    tmp = Path(tempfile.mkdtemp())
    y, x = np.mgrid[0:1080, 0:1920]
    plate = np.dstack([(40 + x / 1920 * 90 + y / 1080 * 30) % 256, (110 + np.sin(x / 90) * 30) % 256, (70 + y / 1080 * 80) % 256])
    Image.fromarray(plate.astype(np.uint8)).save(tmp / 'plate.png')
    code = script.read_text().replace("SOURCE=Path('/mnt/data/Dafin_clean_source_check.png')", f"SOURCE=Path({str(tmp / 'plate.png')!r})")
    (tmp / f'{name}.py').write_text(code)
    return load_module(tmp / f'{name}.py', name)


def check_pil(m, pairs, frames):
    out = []
    for name, fn in pairs:
        r = render.Pil1x(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:
            mx, n = diff(np.array(fn(i / 25)), np.array(r.draw(i / 25, m.BASE)))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_stage05(src: Path, frames):
    m = plate_adapter(src / 'render_stage05.py', 'stage05_adapter')
    return check_pil(m, (('05_TutorialStep', m.a_frame), ('05_PrecisionCallout', m.b_frame), ('05_PullQuote', m.c_frame)), frames)


def check_stage06(src: Path, frames):
    m = plate_adapter(src / 'render_stage06.py', 'stage06_adapter')
    return check_pil(m, (('06_Metric', m.frame_a), ('06_Location', m.frame_c)), frames)


def check_stage07(src: Path, frames):
    """Part5 Stage07 (pil1x) through the plate adapter. Kinetic is frame_a as rendered; Numbered
    Insights v2 and Question & Answer v3 are frame_b/frame_c with the typography passes'
    fonts (render_typography_v2.py, then render_targeted_fixes_v3.py), set here as those scripts
    set them. The frame's matte is the port's base layer; its footage crops are the test start."""
    from PIL import Image, ImageFont
    s7 = plate_adapter(next(src.glob('*render_stage07.py')), 'stage07_adapter')
    PT, f = '/usr/share/fonts/truetype/paratype/', ImageFont.truetype
    s7.B_S.update({'eyebrow': s7.spr('DE ȚINUT MINTE', f(PT + 'PTS75F.ttf', 26), s7.TEAL),
                   'title': s7.spr('3 PRINCIPII', f('/usr/share/fonts/opentype/roboto/slab/RobotoSlab-Bold.otf', 80), s7.PAPER),
                   'sub': s7.spr('Un ghid scurt, fără complicații.', f(PT + 'PTC55F.ttf', 28), (204, 213, 213, 255)),
                   'idxs': [s7.spr(x, f(PT + 'PTC55F.ttf', 28), (153, 195, 195, 255)) for x in ('01', '02', '03')],
                   'rows': [s7.spr(x, f(PT + 'PTS75F.ttf', 62), s7.PAPER) for x in ('CLARITATE', 'RITM', 'CONSECVENȚĂ')]})
    s7.C_S.update({'eyebrow': s7.spr('O ÎNTREBARE ESENȚIALĂ', f(PT + 'PTC75F.ttf', 27), s7.GOLD),
                   'answer_tag': s7.spr('RĂSPUNSUL', f(PT + 'PTC55F.ttf', 27), (27, 31, 33, 255)),
                   'sub': s7.spr('Dincolo de prima impresie.', f(PT + 'PTC55F.ttf', 27), (186, 194, 193, 255)),
                   'line1': s7.spr('CUM FACEM', f(PT + 'PTF55F.ttf', 130), s7.PAPER),
                   'line2': s7.spr('SĂ CONTEZE?', f(PT + 'PTF55F.ttf', 130), s7.PAPER),
                   'answer': s7.spr('PRIN DETALII.', f(PT + 'PTF75F.ttf', 74), s7.PAPER)})
    W, H = 1920, 1080
    a0 = Image.new('RGBA', (W, H), (17, 23, 28, 255)); a0.alpha_composite(s7.photo.crop((520, 0, 1420, 1080)).convert('RGBA'), (1020, 0))
    b0 = Image.new('RGBA', (W, H), (15, 21, 27, 255)); b0.alpha_composite(s7.photo.crop((446, 0, 1496, 1080)).convert('RGBA'), (0, 0))
    c0 = Image.new('RGBA', (W, H), (20, 22, 25, 255))
    out = []
    for name, fn, start in (('07_Kinetic', s7.frame_a, a0), ('07_Insights_v2', s7.frame_b, b0), ('07_QA_v3', s7.frame_c, c0)):
        r = render.Pil1x(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:  # the proofs were encoded from RGB: compare RGB
            mx, n = diff(np.array(fn(i / 25).convert('RGB')), np.array(r.draw(i / 25, start).convert('RGB')))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_stage08_cinematic(src: Path, frames):
    """Stage08 Cinematic Statement, four typefaces: overlay_fast on the script's own charcoal BG."""
    m = load_module(src / 'render_font_alternatives.py', 'stage08_cinematic')
    out = []
    for k, key in (('Garamond', 'A_EB_Garamond_Regular'), ('Inter', 'B_Inter_Display_Medium'),
                   ('RobotoSlab', 'C_Roboto_Slab_Bold'), ('Lato', 'D_Lato_Heavy')):
        spr, _ = m.glyph_sprite(m.CHOSEN[key])
        name = '08_Cinematic_' + k
        r = render.Pil1x(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:
            mx, n = diff(m.overlay_fast(m.BACKGROUND, spr, i / 25)[:, :, ::-1], np.array(r.draw(i / 25, m.BG).convert('RGB')))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_dark_chapter_a(src: Path, frames):
    """Editorial Chapter A Dark v2 over the script's own backdrop. TEST-ONLY adapter: its QA output
    folder is moved to a temporary one (the script writes text_bounds.json on import)."""
    import tempfile
    tmp = Path(tempfile.mkdtemp())
    code = (src / 'render_a_dark_v2.py').read_text().replace(
        "BASE=Path('/mnt/data/Dafin_Chapter_A_Dark_v2_Corrected')", f"BASE=Path({str(tmp)!r})")
    (tmp / 'render_a_dark_v2_adapter.py').write_text(code)
    m = load_module(tmp / 'render_a_dark_v2_adapter.py', 'dark_a_v2')
    r = render.Pil1x(core.load_scene(HERE / 'scenes' / '04_Dark_Chapter_A_v2.scene.json'))
    bad = []
    for i in frames:
        mx, n = diff(np.array(m.draw_frame(i / 25).convert('RGB')), np.array(r.draw(i / 25, m.BASE_IMAGE).convert('RGB')))
        if mx:
            bad.append({'frame': i, 'max': mx, 'pixels': n})
    return [{'example': '04_Dark_Chapter_A_v2', 'frames': len(frames), 'mismatched': bad}]


def check_stage09(src: Path, frames):
    """Stage09 A_Crisp and C_Noto (render_stage09_refinements.py over reference_render_stage09.py)
    and B7 (the B Art Direction v4 render.py), each over its own plate. `src` holds the three
    scripts. TEST-ONLY adapters: the portrait photo is a generated plate, the scripts' import paths
    point into a temporary folder, and B7's candidate list leaves out B6 (Clear Sans) when that
    font is not installed (the script asserts every candidate's font)."""
    import tempfile, re
    from PIL import Image
    tmp = Path(tempfile.mkdtemp())
    y, x = np.mgrid[0:1080, 0:1920]
    plate = np.dstack([(40 + x / 1920 * 90 + y / 1080 * 30) % 256, (110 + np.sin(x / 90) * 30) % 256, (70 + y / 1080 * 80) % 256])
    Image.fromarray(plate.astype(np.uint8)).save(tmp / 'plate.png')
    o = (src / 'reference_render_stage09.py').read_text().replace(
        "CLEAN='/mnt/data/Dafin_clean_source_check.png'", f"CLEAN={str(tmp / 'plate.png')!r}")
    (tmp / 'stage09_orig.py').write_text(o)
    r9 = (src / 'render_stage09_refinements.py').read_text().replace(
        "ORIGINAL='/mnt/data/Dafin_Part5_Stage09_ExpressiveTitles_16x9/scripts/render_stage09.py'", f"ORIGINAL={str(tmp / 'stage09_orig.py')!r}")
    (tmp / 'stage09_ref.py').write_text(r9)
    b7 = (src / 'render.py').read_text().replace(
        "SRC='/mnt/data/Dafin_Stage09_TypographyRefinement_v2/scripts/reference_render_stage09.py'", f"SRC={str(tmp / 'stage09_orig.py')!r}")
    if not Path('/usr/share/fonts/truetype/clear-sans/ClearSans-Bold.ttf').exists():
        b7 = re.sub(r"\n    'B6_Clear_Sans_Bold':[^\n]*", '', b7, count=1)
    (tmp / 'stage09_b7.py').write_text(b7)
    m = load_module(tmp / 'stage09_ref.py', 'stage09_ref')
    mb = load_module(tmp / 'stage09_b7.py', 'stage09_b7')
    out = []
    for name, fn, bg in (('09_WordRelay_A1', m.VARIANTS['A_Crisp'], m.orig.A_BG),
                         ('09_SplitMotion_C1', m.VARIANTS['C_Noto'], m.orig.C_BG),
                         ('09_WordShift_B7', lambda t: mb.frame_b(t, 'B7_Noto_Display_Black_Optical'), mb.orig.B_BG)):
        r = render.Pil1x(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:
            mx, n = diff(np.array(fn(i / 25).convert('RGB')), np.array(r.draw(i / 25, bg).convert('RGB')))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_stage11(src: Path, frames):
    """Stage11 A Arc Resolve and B Phrase Reflow (render_stage11.py frame_a / frame_b, pil1x over
    the script's own gradients). TEST-ONLY adapter: the script makes output folders next to its
    parent folder on import, so it runs from a temporary copy."""
    import tempfile, shutil
    tmp = Path(tempfile.mkdtemp()) / 'scripts'
    tmp.mkdir()
    shutil.copy(src / 'render_stage11.py', tmp / 'render_stage11.py')
    m = load_module(tmp / 'render_stage11.py', 'stage11')
    out = []
    for name, fn, bg in (('11_ArcResolve', m.frame_a, m.BG_A), ('11_PhraseReflow', m.frame_b, m.BG_B)):
        r = render.Pil1x(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:
            mx, n = diff(np.array(fn(i / 25)), np.array(r.draw(i / 25, bg.convert('RGBA')).convert('RGB')))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_stage10(src: Path, frames):
    """Stage10 Typography Morph, Masked Light Reveal and Precision Focus (render_stage10.py frame_a/b/c,
    fx1x over the script's backgrounds). TEST-ONLY adapter: the script makes output folders next to
    its parent folder on import, so it runs from a temporary copy."""
    import tempfile, shutil
    tmp = Path(tempfile.mkdtemp()) / 'scripts'
    tmp.mkdir()
    shutil.copy(src / 'render_stage10.py', tmp / 'render_stage10.py')
    m = load_module(tmp / 'render_stage10.py', 'stage10')
    out = []
    for name, fn, bg in (('10_TypographyMorph', m.frame_a, m.BG_A), ('10_MaskedLightReveal', m.frame_b, m.BG_B),
                         ('10_PrecisionFocus', m.frame_c, m.BG_C)):
        r = render.Fx1x(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:
            got = bg.copy()
            r.draw_direct(got, i / 25)
            mx, n = diff(fn(i / 25), got)
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_golden(src: Path, frames):
    """The Golden Run 18 (render_stage25.py … render_stage30.py scene_a/b/c, gold1x straight into
    the scripts' black frame). `src` is the Golden18 folder with 25A … 30C/source. TEST-ONLY
    adapter: each script runs from a temporary copy with its output folder moved there (they make
    their folders on import)."""
    import tempfile, re
    out = []
    for stage in range(25, 31):
        tmp = Path(tempfile.mkdtemp())
        code = (src / f'{stage}A' / 'source' / f'render_stage{stage}.py').read_text()
        code = re.sub(r"ROOT\s*=\s*['\"][^'\"]*['\"]", f"ROOT={str(tmp)!r}", code, count=1)
        (tmp / f'golden{stage}.py').write_text(code)
        m = load_module(tmp / f'golden{stage}.py', f'golden_stage{stage}')
        for k in 'ABC':
            name = f'{stage}{k}'
            r = render.make_renderer(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
            bad = []
            for i in frames:
                got = np.zeros((1080, 1920, 3), np.uint8)
                r.draw_direct(got, i / 25)
                mx, n = diff(m.SCENES[k][1](i / 25), got)
                if mx:
                    bad.append({'frame': i, 'max': mx, 'pixels': n})
            out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_later(src: Path, frames):
    """The later Golden Run stages (32A … 49A, gold1x straight into the scripts' black frame). `src`
    is the B2 folder with <name>/source/render_stageNN*.py. TEST-ONLY adapter: each script runs from
    a temporary copy with its output folder moved there (they make their folders on import)."""
    import tempfile, re
    fonts = HERE.parent.parent / 'scene-fonts'

    def load(path, name):
        tmp = Path(tempfile.mkdtemp())
        code = path.read_text()
        root = f"ROOT=Path({str(tmp)!r})" if re.search(r"ROOT\s*=\s*Path\(", code) else f"ROOT={str(tmp)!r}"
        code = re.sub(r"ROOT\s*=\s*(Path\()?['\"][^'\"]*['\"]\)?", root, code, count=1)
        (tmp / f'{name}.py').write_text(code)
        return load_module(tmp / f'{name}.py', name)

    def script(k):
        if k in ('32A', '32B'):
            m = load(src / '32A' / 'source' / 'render_stage32.py', 'later32')
            if k == '32A':
                g = m.textmask('VECTOR', str(fonts / 'InterDisplay-Bold.otf'), 280, 5)
                return lambda t: m.effect_a(int(round(t * 25)), g)
            g = m.textmask('SOVEREIGN', str(fonts / 'NotoSerifDisplay-MediumItalic.ttf'), 212, 2)
            return lambda t: m.effect_b(int(round(t * 25)), g)
        if k[:2] in ('33', '34'):
            return load(src / k / 'source' / f'render_stage{k[:2]}.py', f'later{k}').SCENES[k][1]().frame
        if k[:2] == '35':
            return load(src / k / 'source' / 'render_stage35.py', f'later{k}').SCENES[k]().frame
        if k == '39A':
            return load(src / k / 'source' / 'render_stage39.py', 'later39').Reflow().frame
        if k == '48A':
            m = load(src / k / 'source' / 'render_stage48_ripple.py', 'later48')
            return lambda t: m.frame(int(round(t * 25)))
        return load(src / k / 'source' / 'render_stage49.py', 'later49').Signal().compose

    out = []
    for name in ('32A', '32B', '33A', '33B', '34A', '34B', '35A', '35B', '39A', '48A', '49A'):
        want = script(name)
        r = render.make_renderer(core.load_scene(HERE / 'scenes' / f'{name}.scene.json'))
        bad = []
        for i in frames:
            got = np.zeros((1080, 1920, 3), np.uint8)
            r.draw_direct(got, i / 25)
            mx, n = diff(want(i / 25), got)
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        out.append({'example': name, 'frames': len(frames), 'mismatched': bad})
    return out


def check_drafts(src: Path, frames):
    """draft1x (the Stage 54–67 library and the favourite styles): the reference runs the frozen
    scripts in drafts/; this checks it against each source package's archived lossless
    output/alpha.mkv (decoded with ffmpeg). `src` holds the unpacked <asset>_<NAME>_v<N> folders.
    RGB under alpha 0 is not compared (it carries no colour)."""
    import subprocess
    out = []
    for p in sorted((HERE / 'scenes').glob('*.scene.json')):
        sc = core.load_scene(p)
        if sc.profile != 'draft1x':
            continue
        asset = sc.raw['source']['asset']
        mkv = next(src.glob(f'{asset}_*/*/output/alpha.mkv'), None)
        if mkv is None:
            out.append({'example': p.stem, 'missing': 'alpha.mkv'})
            continue
        raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(mkv), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'],
                             capture_output=True, check=True).stdout
        want = np.frombuffer(raw, np.uint8).reshape(-1, sc.height, sc.width, 4)
        r = render.make_renderer(sc)
        bad = []
        fs = [i for i in frames if i < len(want)]
        for i in fs:
            got = np.asarray(r.draw(i / 25)).astype(np.int32)
            d = np.abs(got - want[i].astype(np.int32))
            d[(got[..., 3] == 0) & (want[i][..., 3] == 0)] = 0
            if d.max():
                bad.append({'frame': i, 'max': int(d.max()), 'pixels': int((d.max(axis=2) > 0).sum())})
        out.append({'example': p.stem.replace('.scene', ''), 'frames': len(fs), 'mismatched': bad})
    return out


def check_chapters_v4(src: Path, frames):
    """Chapter A v4 / B v4 against the reconstruction script, over its plain preview background and
    as alpha. (RECONSTRUCTED_APPROX: the original v4 script is SOURCE_MISSING.)"""
    from PIL import Image
    m = load_module(src / 'dafin_chapters_v4_recon.py', 'chapters_v4_recon')
    plain = np.full((1080, 1920, 3), (34, 36, 40), np.uint8)
    res = []
    for w in 'AB':
        sc = m.load_scene(w)
        r = render.Cov1x(core.load_scene(HERE / 'scenes' / f'04_Chapter_{w}_v4.scene.json'))
        bad = []
        for i in frames:
            t = i / 25
            mx, n = diff(m.render(sc, t, plain).astype(np.uint8), np.array(r.draw(t, Image.fromarray(plain))))
            ma, na = diff(m.render(sc, t, alpha_out=True), np.array(r.draw(t)))
            if mx or ma:
                bad.append({'frame': i, 'max': max(mx, ma), 'pixels': n + na})
        res.append({'example': f'04_Chapter_{w}_v4', 'frames': len(frames), 'mismatched': bad})
    return res


def check_stage13_primitives(src: Path):
    """Shapes the two ports do not use, against the frozen Stage13 helpers (and Stage15's plate)."""
    b = load_module(src / 'frozen_stage13_approved_renderer_reference.py', 'stage13_frozen')
    s15 = load_module(src / 'render_stage15.py', 'stage15_original') if (src / 'render_stage15.py').exists() else None
    OFF, AQUA = list(b.OFF), list(b.AQUA)
    raw = {'format': core.FORMAT_ID, 'version': 1, 'id': 'prims', 'canvas': {'width': 1920, 'height': 1080},
           'timing': {'duration': 6, 'fps': 25}, 'render': {'profile': 'sprite2x'},
           'fonts': {'semi': {'file': Path(b.FONT_SEMI).name}},
           'actors': [
               {'id': 'key', 'type': 'group', 'flatten': True, 'at': [347, 568], 'size': [213, 107], 'children': [
                   {'id': 'cap', 'type': 'roundRect', 'box': [2, 2, 210, 104], 'radius': 14, 'fill': [23, 32, 39, 244],
                    'strokeColor': AQUA + [255], 'stroke': 2},
                   {'id': 'label', 'type': 'text', 'text': 'CTRL', 'font': 'semi', 'size': 43, 'color': OFF,
                    'align': {'h': 'center', 'v': 'center', 'dy': -2}}]},
               {'id': 'ring', 'type': 'ring', 'box': [402, 440, 452, 490], 'color': AQUA, 'stroke': 2},
               {'id': 'plate', 'type': 'group', 'flatten': True, 'at': [382, 703], 'size': [1112, 217], 'children': [
                   {'id': 'body', 'type': 'roundRect', 'box': [2, 2, 1109, 214], 'radius': 22, 'fill': [27, 36, 44, 245],
                    'strokeColor': [80, 99, 107, 232], 'stroke': 2},
                   {'id': 'lip', 'type': 'line', 'from': [28, 8], 'to': [1084, 8], 'color': [171, 188, 190], 'alpha': 52, 'width': 2}]},
               {'id': 'check', 'type': 'route', 'points': [[414, 464], [424, 473], [440, 454]], 'color': AQUA, 'width': 4,
                'in': {'start': 1, 'dur': 0.38, 'from': {'progress': 0}}},
           ]}
    sc = core.load_scene(raw)
    r = render.Sprite2x(sc)
    by = {a['id']: a for a in sc.actors}
    res = {}
    pairs = [('key', r.group_sprite(by['key'], [by['cap'], by['label']]), b.keycap_sprite('CTRL', 213)),
             ('ring', r.shape_sprite(by['ring'])[0], b.check_ring_sprite())]
    if s15:
        pairs.append(('plate', r.group_sprite(by['plate'], [by['body'], by['lip']]), s15.rounded_plate(1112, 217)))
    for name, mine, theirs in pairs:
        res[name] = bool(np.array_equal(mine.rgb, theirs.rgb) and np.array_equal(mine.alpha, theirs.alpha))
    ok = True
    for t in (1.0, 1.1, 1.2, 1.3, 1.5):
        c1 = b.BASE.copy(); b.route(c1, [(414, 464), (424, 473), (440, 454)], b.enter(t, 1, .38), b.AQUA, 4)
        c2 = b.BASE.copy(); r._draw(by['check'], core.channels(by['check'], t), c2, None)
        ok &= bool(np.array_equal(c1, c2))
    res['route'] = ok
    return {'example': 'stage13 primitives', 'frames': 0, 'mismatched': [k for k, v in res.items() if not v], 'checked': sorted(res)}


def patched_module(path: Path, name: str, swaps: dict):
    """An original script with its absolute font paths swapped for ours (the scripts are never edited on disk)."""
    src = path.read_text(encoding='utf-8')
    for a, b in swaps.items():
        src = src.replace(a, b)
    spec = importlib.util.spec_from_loader(name, loader=None)
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    m.__file__ = str(path)
    exec(compile(src, str(path), 'exec'), m.__dict__)
    return m


NOTO = '/usr/share/fonts/truetype/noto'
SYMBOLS = NOTO + '/NotoSansSymbols2-Regular.ttf'


def check_keycaps13(src: Path, frames, font_dir: Path):
    """Smart Keycaps at default values against Stage13 A (13_A_Shortcut_Keys)."""
    m = patched_module(src / 'render_stage13_practical_overlays.py', 'stage13_a_original', {NOTO: str(font_dir)})
    sc = core.load_scene(HERE / 'scenes' / '13_A_Shortcut_Keys.scene.json')
    job = render.Job(sc, font_dirs=[font_dir])
    bad = []
    for i in frames:
        mx, n = diff(m.frame(m.scene_a, i / 25), job.direct_frame(i))
        if mx:
            bad.append({'frame': i, 'max': mx, 'pixels': n})
    return {'example': '13_A_Shortcut_Keys (Smart Keycaps)', 'frames': len(frames), 'mismatched': bad}


def check_keycaps13c(src: Path, frames, font_dir: Path, symbols: Path | None):
    """Smart Keycaps at default values against Stage13C U1/U2/U3. The Mac keys need NotoSansSymbols2:
    pass --symbols with the proof's file; without it a stand-in draws BOTH sides (mechanics only)."""
    stand_in = symbols is None
    sym = str(symbols) if symbols else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
    swaps = {SYMBOLS: sym, NOTO: str(font_dir)}
    frozen = src / 'original_render_stage13_v6_0_4_FROZEN_COPY.py'
    patched = Path(__import__('tempfile').mkdtemp()) / frozen.name
    patched.write_text(frozen.read_text(encoding='utf-8').replace(NOTO, str(font_dir)), encoding='utf-8')
    m = patched_module(src / 'render_stage13C_universal_shortcut.py', 'stage13c_original',
                       {**swaps, "Path(__file__).resolve().parent/'original_render_stage13_v6_0_4_FROZEN_COPY.py'": f"Path({str(patched)!r})"})
    res = []
    for case, asset in (('U1_Universal_Horizontal_Copy', '13C_U1_Universal_Horizontal_Copy'),
                        ('U2_Universal_Vertical_Paste', '13C_U2_Universal_Vertical_Paste'),
                        ('U3_Mac_Dual_Names_Force_Quit', '13C_U3_Mac_Dual_Names_Force_Quit')):
        raw = json.loads((HERE / 'scenes' / f'{asset}.scene.json').read_text(encoding='utf-8'))
        if stand_in:
            raw['fonts']['symbols'] = {'family': 'DejaVu Sans (stand-in)', 'file': sym}
        job = render.Job(core.load_scene(raw), font_dirs=[font_dir])
        ref = m.UniversalScene(case)
        bad = []
        for i in frames:
            mx, n = diff(ref.frame(i / 25), job.direct_frame(i))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        res.append({'example': asset + (' [stand-in symbol font: mechanics only]' if stand_in else ''),
                    'frames': len(frames), 'mismatched': bad})
    return res


def _patched_frozen(src: Path, font_dir: Path):
    frozen = src / 'original_render_stage13_v6_0_4_FROZEN_COPY.py'
    patched = Path(__import__('tempfile').mkdtemp()) / frozen.name
    patched.write_text(frozen.read_text(encoding='utf-8').replace(NOTO, str(font_dir)), encoding='utf-8')
    return patched


def check_keycaps13b(src: Path, frames, font_dir: Path):
    """Smart Keycaps at default values against Stage13B A1-A4 (dynamic-width cases)."""
    patched = _patched_frozen(src, font_dir)
    m = patched_module(src / 'render_stage13B_shortcut_flex.py', 'stage13b_original',
                       {NOTO: str(font_dir), "Path(__file__).resolve().parent/'original_render_stage13_v6_0_4_FROZEN_COPY.py'": f"Path({str(patched)!r})"})
    res = []
    for case, asset in (('A1_Single_Function_Key', '13B_A1_Single_Function_Key'),
                        ('A2_Two_Mixed_Keys', '13B_A2_Two_Mixed_Keys'),
                        ('A3_Four_Mixed_Keys', '13B_A3_Four_Mixed_Keys'),
                        ('A4_Wide_Spacebar', '13B_A4_Wide_Spacebar')):
        job = render.Job(core.load_scene(HERE / 'scenes' / f'{asset}.scene.json'), font_dirs=[font_dir])
        ref = m.Scene(m.CASES[case])
        bad = []
        for i in frames:
            mx, n = diff(ref.frame(i / 25), job.direct_frame(i))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        res.append({'example': asset, 'frames': len(frames), 'mismatched': bad})
    return res


def check_keycaps13d(src: Path, frames, font_dir: Path, symbols: Path | None):
    """Smart Keycaps at default values against Stage13D U1/U2/U3 (the English 13C)."""
    stand_in = symbols is None
    sym = str(symbols) if symbols else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
    patched = _patched_frozen(src, font_dir)
    m = patched_module(src / 'render_stage13D_universal_shortcut_english.py', 'stage13d_original',
                       {SYMBOLS: sym, NOTO: str(font_dir),
                        "Path(__file__).resolve().parent/'original_render_stage13_v6_0_4_FROZEN_COPY.py'": f"Path({str(patched)!r})"})
    res = []
    for case in ('U1_Universal_Horizontal_Copy_EN', 'U2_Universal_Vertical_Paste_EN', 'U3_Mac_Dual_Names_Force_Quit_EN'):
        asset = '13D_' + case
        raw = json.loads((HERE / 'scenes' / f'{asset}.scene.json').read_text(encoding='utf-8'))
        if stand_in:
            raw['fonts']['symbols'] = {'family': 'DejaVu Sans (stand-in)', 'file': sym}
        job = render.Job(core.load_scene(raw), font_dirs=[font_dir])
        ref = m.UniversalScene(case)
        bad = []
        for i in frames:
            mx, n = diff(ref.frame(i / 25), job.direct_frame(i))
            if mx:
                bad.append({'frame': i, 'max': mx, 'pixels': n})
        res.append({'example': asset + (' [stand-in symbol font: mechanics only]' if stand_in else ''),
                    'frames': len(frames), 'mismatched': bad})
    return res


def check_letter_spacing():
    """The spaced 03b scene (letterSpacing 2.42, pens snapped as PIL does: scene_core.pil_pen_px)
    against the golden frames the native painter is gated on, exactly."""
    data = HERE.parent.parent / 'tests' / 'data' / 'scene-titles'
    from PIL import Image
    job = render.Job(core.load_scene(data / '03b_LT_B_25_spaced.scene.json'))
    bad = []
    for png in sorted((data / '03b_LT_B_25_spaced').glob('*.png')):
        i = int(png.stem)
        mx, n = diff(np.asarray(Image.open(png).convert('RGBA')), job.alpha_frame(i))
        if mx:
            bad.append({'frame': i, 'max': mx, 'pixels': n})
    return {'example': '03b_LT_B_25_spaced (letterSpacing)', 'frames': 5, 'mismatched': bad}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--stage15', type=Path)
    ap.add_argument('--stage14', type=Path)
    ap.add_argument('--stage12', type=Path, help='Stage12_AnchorFamily source folder')
    ap.add_argument('--stage12b', type=Path, help='Stage12B_AnchorIndexFlexible source folder')
    ap.add_argument('--anchor-v4', type=Path, help='render_anchor_note_static_v4.py')
    ap.add_argument('--stage03b', type=Path)
    ap.add_argument('--stage13', type=Path, help='folder with frozen_stage13_approved_renderer_reference.py')
    ap.add_argument('--stage03b-crev', type=Path, help='folder with C_25fps_refined_source.py')
    ap.add_argument('--stage05', type=Path, help='folder with render_stage05.py')
    ap.add_argument('--stage06', type=Path, help='folder with render_stage06.py')
    ap.add_argument('--stage07', type=Path, help='folder with render_stage07.py')
    ap.add_argument('--dark-chapter-a', type=Path, help='folder with render_a_dark_v2.py')
    ap.add_argument('--stage09', type=Path, help='folder with reference_render_stage09.py, render_stage09_refinements.py, render.py (B7)')
    ap.add_argument('--stage11', type=Path, help='folder with render_stage11.py')
    ap.add_argument('--stage10', type=Path, help='folder with render_stage10.py')
    ap.add_argument('--golden', type=Path, help='the Golden18 folder (25A … 30C, each with source/render_stageNN.py)')
    ap.add_argument('--later', type=Path, help='the B2 later-stages folder (32A … 49A, each with source/render_stageNN*.py)')
    ap.add_argument('--drafts', type=Path, help='the unpacked Stage 54–69 source packages (<asset>_<NAME>_v<N>/…/output/alpha.mkv)')
    ap.add_argument('--chapters-v4', type=Path, help='folder with dafin_chapters_v4_recon.py + chapters_v4_params.json')
    ap.add_argument('--stage08-cinematic', type=Path, help='folder with render_font_alternatives.py')
    ap.add_argument('--stage13c', type=Path, help='folder with render_stage13C_universal_shortcut.py + its frozen copy')
    ap.add_argument('--keycaps13', type=Path, help='Stage13_PracticalOverlays .../source (render_stage13_practical_overlays.py)')
    ap.add_argument('--keycaps13c', type=Path, help='Stage13C_UniversalShortcut .../source (render_stage13C_universal_shortcut.py + frozen copy)')
    ap.add_argument('--keycaps13b', type=Path, help='Stage13B_ShortcutFlex .../source (render_stage13B_shortcut_flex.py + frozen copy)')
    ap.add_argument('--keycaps13d', type=Path, help='Stage13D_UniversalShortcut_English .../source (render_stage13D_universal_shortcut_english.py + frozen copy)')
    ap.add_argument('--font-dir', type=Path, default=HERE.parent.parent / 'scene-fonts')
    ap.add_argument('--symbols', type=Path, help='the proofs\' NotoSansSymbols2-Regular.ttf')
    ap.add_argument('--frames', default='all')
    o = ap.parse_args()
    frames = list(range(150)) if o.frames == 'all' else [int(v) for v in o.frames.split(',')]

    def fps_frames(fps):  # the 60 fps proofs have 360 frames
        return range(int(round(6 * fps))) if o.frames == 'all' else frames
    res = [check_letter_spacing()]
    if o.stage15:
        res.extend(check_stage15(o.stage15, frames))
    if o.stage14:
        res.extend(check_stage14(o.stage14, frames))
    if o.stage05:
        res.extend(check_stage05(o.stage05, frames))
    if o.stage06:
        res.extend(check_stage06(o.stage06, frames))
    if o.stage07:
        res.extend(check_stage07(o.stage07, frames))
    if o.stage09:
        res.extend(check_stage09(o.stage09, frames))
    if o.stage11:
        res.extend(check_stage11(o.stage11, frames))
    if o.stage10:
        res.extend(check_stage10(o.stage10, frames))
    if o.golden:
        res.extend(check_golden(o.golden, frames))
    if o.later:
        res.extend(check_later(o.later, frames))
    if o.drafts:
        res.extend(check_drafts(o.drafts, frames))
    if o.chapters_v4:
        res.extend(check_chapters_v4(o.chapters_v4, frames))
    if o.dark_chapter_a:
        res.extend(check_dark_chapter_a(o.dark_chapter_a, frames))
    if o.stage08_cinematic:
        res.extend(check_stage08_cinematic(o.stage08_cinematic, frames))
    if o.stage13c:
        res.extend(check_stage13c(o.stage13c, frames))
    if o.stage12 or o.stage12b or o.anchor_v4:
        res.extend(check_anchors(o.stage12, o.stage12b, o.anchor_v4, frames))
    if o.stage03b:
        res.extend(check_stage03b(o.stage03b, fps_frames))
    if o.stage03b_crev:
        res.extend(check_stage03b_crev(o.stage03b_crev, fps_frames))
    if o.stage13:
        res.append(check_stage13_primitives(o.stage13))
        res.extend(check_stage13_scenes(o.stage13, frames))
    if o.keycaps13:
        res.append(check_keycaps13(o.keycaps13, frames, o.font_dir))
    if o.keycaps13c:
        res.extend(check_keycaps13c(o.keycaps13c, frames, o.font_dir, o.symbols))
    if o.keycaps13b:
        res.extend(check_keycaps13b(o.keycaps13b, frames, o.font_dir))
    if o.keycaps13d:
        res.extend(check_keycaps13d(o.keycaps13d, frames, o.font_dir, o.symbols))
    print(json.dumps(res, indent=1))
    return 1 if any(r['mismatched'] for r in res) or not res else 0


if __name__ == '__main__':
    sys.exit(main())
