"""Writes tools/scene-ref/scenes/<asset>.scene.json for the Stage 91–103 titles (2026-12-12 handoff)
from each kept script's own settings (drafts/<ID>/render/render.py, first lines) and the approval
records below. Run once after a script or a record changes:  python3 build_stage91_scenes.py

Every title is one text actor of the draft1x profile; its effect names the kind and carries the
second line and the title's own settings as {param} slots. `timing.hold` is the script's own static
hold (entry end → exit start): the clip stretches there, entrances stay at the start and exits at
the end (96A/96B have none: their historical timing is normalised to the clip, docs/scene-titles.md).
"""
import ast
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent

# asset: (kind, label, category, unused)
TITLES = {
    '91B_Contratimp_v1': ('contratimp', 'Contratimp', 'Cinematic', None),
    '92A_Witching_Hour_v2': ('witchinghour', 'Witching Hour', 'Holidays', None),
    '92B_Christmas_Evergreen_v3': ('christmasevergreen', 'Christmas Evergreen', 'Holidays', None),
    '93C_Paschal_Vigil_v1': ('paschalvigil', 'Paschal Vigil', 'Sacred', None),
    '94C_Lily_Annunciation_v1': ('annunciation', 'Lily Annunciation', 'Sacred', None),
    '95A_Quiet_Hour_v1': ('quiethour', 'Quiet Hour', 'Cinematic', None),
    '95B_Breaking_Point_v1': ('breakingpoint', 'Breaking Point', 'Cinematic', None),
    '95C_Field_Notes_v1': ('fieldnotes', 'Field Notes', 'Editorial', None),
    '96A_Fault_Line_v1': ('faultline', 'Fault Line', 'Cinematic', None),
    '96B_Monolith_v1': ('monolith', 'Monolith', 'Cinematic', None),
    '97A_Horizon_Fold_v1': ('horizonfold', 'Horizon Fold', 'Cinematic', None),
    '97B_Long_Exposure_v1': ('longexposure', 'Long Exposure', 'Cinematic', None),
    '97C_Chapter_Reel_v1': ('chapterreel', 'Chapter Reel', 'Editorial', None),
    '98A_Silver_Etch_v1': ('silveretch', 'Silver Etch', 'Elegant', None),
    '98B_Imprint_v1': ('imprint', 'Imprint', 'Cinematic', None),
    '98C_Margin_of_Meaning_v1': ('marginofmeaning', 'Margin of Meaning', 'Editorial', None),
    '99A_Prism_Passage_v1': ('prismpassage', 'Prism Passage', 'Cinematic', None),
    '99B_Focal_Planes_v1': ('focalplanes', 'Focal Planes', 'Cinematic', None),
    '99C_Ribbon_Cut_v1': ('ribboncut', 'Ribbon Cut', 'Editorial', None),
    '100A_Undercurrent_v1': ('undercurrent', 'Undercurrent', 'Cinematic', None),
    '100C_Counterform_v1': ('counterform', 'Counterform', 'Editorial', None),
    '101A_Raking_Light_v1': ('rakinglight', 'Raking Light', 'Elegant', None),
    '101B_Echo_Convergence_v1': ('echoconvergence', 'Echo Convergence', 'Cinematic', None),
    '101C_Hinge_Sequence_v1': ('hingesequence', 'Hinge Sequence', 'Elegant', None),
    '102A_Sidelong_v1': ('sidelong', 'Sidelong', 'Editorial', None),
    '102B_Redacted_v1': ('redacted', 'Redacted', 'Editorial', None),
    '102C_Weight_Transfer_v1': ('weighttransfer', 'Weight Transfer', 'Cinematic', None),
    '103A_Iris_Gate_v1': ('irisgate', 'Iris Gate', 'Cinematic', None),
    '103B_Suspension_v1': ('suspension', 'Suspension', 'Cinematic', None),
    '103C_Tessera_v1': ('tessera', 'Tessera', 'Editorial', None),
}

# The approval overlay of the handoff (APPROVAL_AND_INTAKE.json): mp4 and renderer sha256.
RECORDS = HERE / 'drafts' / 'proof' / 'stage91_approvals.json'

PACKAGE = {
    'NotoSansDisplay-': 'Debian fonts-noto-extra 20201225-2 (googlefonts/noto-fonts)',
    'NotoSerifDisplay-': 'Debian fonts-noto-core / fonts-noto-extra 20201225-2 (googlefonts/noto-fonts)',
    'NotoSans-': 'Debian fonts-noto-core 20201225-2 (googlefonts/noto-fonts)',
    'Cantarell-': 'Debian fonts-cantarell 0.303 (GNOME cantarell-fonts)',
    'Lato-': 'Lato 2.015 (Google Fonts build of the 2015-08-06 release; the proofs used Debian fonts-lato 2.015-1)',
    'DejaVu': 'DejaVu Fonts 2.37 (scene-fonts/dejavu; the proofs used Debian fonts-dejavu-core 2.37-8)',
}
# Substitutes for files the proofs drew with but that are not shipped byte for byte (scene-fonts/README.md)
SUBSTITUTE = {
    'DejaVuSerif-Bold.ttf': '8ffc6ac18d52250940d4cafddb415ed5ed63925b0f68c82e71bd6956eb2b0053',
    'Lato-Regular.ttf': 'd636e4683231f931eda222d588e944d082bfd3bdba02f928bee461c0f185b251',
    'Lato-Black.ttf': '808c62839c62dbce7de689af7603666fc7f8b81e0df537d8a5212c87580d4337',
}


def first_literal(src, name):
    """The script's own settings dictionary (CFG / SETTINGS), read without running the script."""
    tree = ast.parse(src)
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, 'id', None) == name for t in node.targets):
            return ast.literal_eval(node.value)
    return None


# Cantarell-VF.otf (0.303) could not be obtained for this build: 102C uses Source Sans 3, another
# humanist sans with a real weight axis (200–900) covering every weight the title animates (280–800).
# Its look differs from the approved MP4; creator review pending (docs/scene-titles.md).
REPLACE = {'Cantarell-VF.otf': ('SourceSans3-VF.ttf', '042fe2cc0b933e328410d7acbd0aa6a1873dca5aef81875f4bc214b08825c7b9',
                                'Source Sans 3 3.052 variable (Google Fonts, OFL), standing in for Cantarell-VF 0.303')}


def font(file, sha):
    if file in REPLACE:
        f, h, pkg = REPLACE[file]
        return {'file': f, 'sha256': h, 'package': pkg, 'replaces': file}
    pkg = next((v for k, v in PACKAGE.items() if file.startswith(k)), '')
    return {'file': file, 'sha256': SUBSTITUTE.get(file, sha), 'package': pkg}


def build(asset):
    kind, label, category, _ = TITLES[asset]
    src = (HERE / 'drafts' / asset / 'render' / 'render.py').read_text()
    rec = json.loads(RECORDS.read_text())[asset]
    cfg = first_literal(src, 'CFG')
    settings = first_literal(src, 'SETTINGS')
    params = []
    effect = {'type': kind}
    hold = None
    bg = [0, 0, 0]
    fonts = {}
    if cfg:  # 95, 97–103
        hashes = cfg['font_hashes']
        fonts['main'] = font(cfg['font'], hashes[cfg['font']])
        fonts['second'] = font(cfg['font2'], hashes[cfg['font2']])
        text, sec, size = cfg['title'], cfg['secondary'], cfg['size']
        hold = [cfg['entry'], round(6.0 - cfg['exit'], 6)]
        bg = cfg['background']
    elif settings and 'font_file' in settings:  # 91B, 92A
        fonts['main'] = font(settings['font_file'], settings['font_sha256'])
        text, sec, size = settings['text'], None, settings['font_size']
        hold = [2.0, 5.2]
        bg = settings['preview_background']
    elif settings:  # 92B, 93C, 94C
        fonts['main'] = font(settings['font_primary'], settings['font_hashes'][0])
        fonts['second'] = font(settings['font_secondary'], settings['font_hashes'][1])
        text, sec = settings['title'], settings['secondary']
        size = settings.get('primary_size') or settings['font_sizes'][0]
        entry = settings.get('entry_end', 2.0)
        hold = [entry, round(6.0 - settings.get('exit_length', 0.92), 6)]
        bg = settings['preview_background']
    else:  # 96A, 96B: literals in the script
        if kind == 'faultline':
            fonts['serif_bold'] = font('DejaVuSerif-Bold.ttf', '')
            fonts['sans_regular'] = font('Lato-Regular.ttf', '')
            text, sec, size = 'FAULT LINE', 'DOCUMENTARY CHAPTER', 126
        else:
            fonts['sans_black'] = font('Lato-Black.ttf', '')
            fonts['sans_regular'] = font('Lato-Regular.ttf', '')
            text, sec, size = 'MONOLITH', 'TRAILER TITLE', 168
    main_key = next(iter(fonts))
    params.append({'id': 'text', 'type': 'text', 'default': text, 'label': 'Title'})
    if sec is not None:
        label2 = 'Chapter number' if kind == 'chapterreel' else ('Second word' if kind == 'weighttransfer' else 'Subtitle')
        params.append({'id': 'secondary', 'type': 'text', 'default': sec, 'label': label2})
        effect['secondary'] = '{secondary}'
    if cfg:  # 95, 97–103 draw from two colours of their own: editable
        hexc = lambda c: '#%02X%02X%02X' % tuple(c)
        params.append({'id': 'color', 'type': 'color', 'default': hexc(cfg['color']), 'label': 'Text colour'})
        params.append({'id': 'accent', 'type': 'color', 'default': hexc(cfg['accent']), 'label': 'Accent colour'})
        effect['color'], effect['accent'] = '{color}', '{accent}'
    status = ('ADAPTATION_GATE: exact historical 6 s reference (normalised timing, full-frame translucent actors); '
              'a stretchable-hold version needs its own creator review' if kind in ('faultline', 'monolith')
              else 'creator external MP4 pass ("They all pass"); native port, creator native sign-off pending')
    timing = {'duration': 6.0, 'fps': 25, 'cadence': 'match'}
    if hold:
        timing['hold'] = hold
    return {
        'format': 'dafin.scene-title', 'version': 1,
        'id': 'dafin.library.' + kind, 'label': label, 'category': category,
        'source': {'asset': asset.split('_')[0], 'version': asset, 'sha256': rec['mp4_sha256'],
                   'renderer_sha256': rec['renderer_sha256'], 'script': f'drafts/{asset}/render/render.py', 'status': status},
        'canvas': {'width': 1920, 'height': 1080},
        'timing': timing,
        'render': {'profile': 'draft1x'},
        'preview': {'background': {'kind': 'solid', 'color': list(bg)}, 'encode': {'preset': 'veryfast', 'crf': 18}},
        'fonts': fonts,
        'params': params,
        'actors': [{'id': 'title', 'role': 'title', 'type': 'text', 'text': '{text}', 'font': main_key, 'size': size,
                    'color': [255, 255, 255], 'at': {'baseline': [960, 540]}, 'effect': effect}],
    }


if __name__ == '__main__':
    for asset in TITLES:
        out = HERE / 'scenes' / f"{asset.split('_')[0]}.scene.json"
        out.write_text(json.dumps(build(asset), indent=1, ensure_ascii=False) + '\n')
        print(out.name)
