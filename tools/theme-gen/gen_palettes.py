"""Writes the Dafin Premium colour themes (dark and light) into resources/themes/bundled.

Design rules, so none of them look "smoke-stained":
  * Dark surfaces are either cool-tinted (hue 160-290) or near-neutral graphite. Warm accents
    (gold, copper, orange, red) sit on neutral graphite, never on a warm-tinted dark surface,
    because a dark warm surface reads as brown.
  * Surfaces step up in even lightness: app < panel < raised < hover < borders.
  * Light themes float white cards on a softly tinted page, with a deep text colour from the
    same hue family. Text keeps WCAG AA on every surface (checked below).
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from colors import hsl, mix, contrast, alpha, darken_to, readable_on, to_hsl  # noqa: E402

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
BUNDLED = os.path.join(ROOT, 'resources/themes/bundled')

# id suffix, label, hue, saturation, primary, gradient end, optional extras
DARK = [
    # Kept as they were (the ones that already looked right): dafin-premium, ocean-depth,
    # glacier-blue, deep-sea. They are not regenerated.
    dict(id='midnight-indigo', label='Midnight Indigo', hue=236, sat=0.34, primary='#8E9BFF', end='#B98CFF'),
    dict(id='violet-dusk', label='Violet Dusk', hue=262, sat=0.30, primary='#A98BFF', end='#5EA8FF'),
    dict(id='orchid-night', label='Orchid Night', hue=282, sat=0.30, primary='#D58BFF', end='#FF77B7'),
    dict(id='twilight-teal', label='Twilight Teal', hue=196, sat=0.34, primary='#2FD6C3', end='#45B8FF'),
    dict(id='emerald-forest', label='Emerald', hue=168, sat=0.30, primary='#3DDC9A', end='#2CC3D6'),
    dict(id='steel-slate', label='Steel Blue', hue=214, sat=0.16, primary='#7CC8FF', end='#A7B4FF'),
    dict(id='oled-black', label='Onyx', hue=240, sat=0.03, primary='#F4F4F6', end='#A9ADB8',
         levels=(0.020, 0.055, 0.090), glow='#C9CDD6', focus='#B4BAC6'),
    dict(id='graphite-gold', label='Graphite Gold', hue=40, sat=0.035, primary='#E6C47C', end='#C49A48',
         glow='#E6C47C', focus='#E6C47C'),
    dict(id='copper-bronze', label='Copper', hue=205, sat=0.08, primary='#EE946A', end='#F4C08E'),
    dict(id='ember-glow', label='Ember', hue=222, sat=0.07, primary='#FFB23E', end='#FF7A2F'),
    dict(id='lava-flow', label='Lava Flow', hue=0, sat=0.0, primary='#FF5A43', end='#FF9B3D',
         levels=(0.035, 0.070, 0.105)),
    dict(id='crimson-night', label='Crimson Noir', hue=248, sat=0.10, primary='#FF4F73', end='#FF8C6B'),
    dict(id='sunset-haze', label='Sunset Haze', hue=252, sat=0.22, primary='#FF9452', end='#FF5C93'),
    dict(id='neon-lime', label='Neon Lime', hue=150, sat=0.08, primary='#C8F43A', end='#3EE08A',
         levels=(0.030, 0.062, 0.095)),
]

LIGHT = [
    dict(id='light', label='Dafin Premium Light', hue=218, sat=0.30, primary='#0F9C70', end='#2F74EC',
         base=True),
    dict(id='platinum', label='Platinum', hue=220, sat=0.06, primary='#16181D', end='#4A4F5C',
         page=0.955, glow='#4A4F5C', focus='#2F6FEB'),
    dict(id='arctic-mint', label='Arctic Mint', hue=172, sat=0.26, primary='#0C9A82', end='#16A9C7'),
    dict(id='jade-garden', label='Jade Garden', hue=150, sat=0.18, primary='#12865F', end='#C69A3A'),
    dict(id='sage-stone', label='Sage', hue=110, sat=0.12, primary='#47855A', end='#7FAE72'),
    dict(id='coral-reef', label='Coral Reef', hue=190, sat=0.30, primary='#F2624F', end='#FF9C6B'),
    dict(id='cherry-blossom', label='Cherry Blossom', hue=340, sat=0.55, primary='#E5487F', end='#F59AC0',
         page=0.965),
    dict(id='rose-quartz', label='Rose Quartz', hue=12, sat=0.30, primary='#C76E83', end='#E7A792',
         page=0.962),
    dict(id='lilac-mist', label='Lilac Mist', hue=258, sat=0.45, primary='#7C5CF6', end='#C07CFF',
         page=0.962),
    dict(id='mulberry', label='Mulberry', hue=318, sat=0.22, primary='#A8326E', end='#DB5F9E'),
    dict(id='tangerine-dream', label='Tangerine', hue=30, sat=0.40, primary='#F06A14', end='#FFB020',
         page=0.962),
    dict(id='solar-gold', label='Ivory Gold', hue=44, sat=0.32, primary='#A87B22', end='#D7B25A',
         page=0.958, ink='#211A0C'),
    dict(id='mustard-ink', label='Ink & Mustard', hue=48, sat=0.18, primary='#1D1F24', end='#3A3D45',
         page=0.945, glow='#D9A21B', focus='#D9A21B', ink='#16171A'),
]


def dark_palette(spec):
    h, s = spec['hue'], spec['sat']
    la, lp, lr = spec.get('levels', (0.050, 0.085, 0.125))
    step = lr - lp
    primary, end = spec['primary'], spec['end']
    p = {}
    p['appBackground'] = hsl(h, s, la)
    p['panelBackground'] = hsl(h, s, lp)
    p['raisedBackground'] = hsl(h, s, lr)
    p['accent'] = hsl(h, s, lr + step * 0.55)
    p['panelAccent'] = p['accent']
    p['popoverHover'] = hsl(h, s, lr + step * 0.9)
    p['skeleton'] = p['raisedBackground']
    p['skeletonHighlight'] = p['popoverHover']
    p['border'] = hsl(h, min(0.6, s * 1.1), lr + step * 1.2)
    p['panelBorder'] = hsl(h, min(0.6, s * 1.1), lr + step * 1.65)
    p['panelMuted'] = hsl(h, s, lr + step * 1.55)
    p['sliderTrack'] = hsl(h, s, lr + step * 3.3)
    p['scrollbarTrack'] = hsl(h, s, (lp + lr) / 2)
    p['scrollbarHandle'] = hsl(h, s, lr + step * 3.6)
    p['scrollbarHandleHover'] = hsl(h, s * 0.9, lr + step * 6)
    p['scrollbarHandlePressed'] = hsl(h, s * 0.8, lr + step * 9)
    p['foreground'] = hsl(h, min(0.25, s) * 0.45, 0.935)
    p['panelForeground'] = p['foreground']
    p['accentForeground'] = hsl(h, min(0.25, s) * 0.4, 0.965)
    p['panelAccentForeground'] = p['accentForeground']
    p['mutedForeground'] = hsl(h, min(0.22, s * 0.7), 0.64)
    p['primary'] = primary
    p['primaryForeground'] = spec.get('primaryFg') or readable_on(primary, dark=hsl(h, 0.35, 0.07))
    p['accentOnPanel'] = primary
    p['searchHighlight'] = alpha(primary, 0.30)
    p['panelSecondaryBg'] = mix(p['panelBackground'], primary, 0.10)
    p['panelSecondaryBorder'] = mix(p['panelBackground'], primary, 0.55)
    p['panelSecondaryForeground'] = primary
    p['exportGradientTop'] = primary
    p['exportGradientBottom'] = end
    p['exportGlow'] = spec.get('glow', end)
    p['snapGuide'] = spec.get('glow', end)
    p['transitionOverlap'] = spec.get('glow', end)
    p['clipVideoPlaceholder'] = p['raisedBackground']
    p['previewLetterbox'] = hsl(h, s, la * 0.6)
    p['textStylePreviewBg'] = p['panelBackground']
    p['textStylePreviewBorder'] = p['panelBorder']
    return p


def light_palette(spec):
    h, s = spec['hue'], spec['sat']
    page = spec.get('page', 0.948)
    primary, end = spec['primary'], spec['end']
    ink = spec.get('ink') or hsl(h, min(0.45, s + 0.1), 0.115)
    p = {}
    p['appBackground'] = hsl(h, s, page)
    p['panelBackground'] = '#FFFFFF'
    p['raisedBackground'] = '#FFFFFF'
    p['accent'] = hsl(h, s, page - 0.015)
    p['panelAccent'] = hsl(h, s, page - 0.012)
    p['popoverHover'] = hsl(h, s, page - 0.008)
    p['skeleton'] = hsl(h, s, page - 0.03)
    p['skeletonHighlight'] = hsl(h, s, min(0.99, page + 0.025))
    p['border'] = hsl(h, s * 0.9, page - 0.055)
    p['panelBorder'] = hsl(h, s * 0.9, page - 0.050)
    p['panelMuted'] = hsl(h, s * 0.9, page - 0.06)
    p['sliderTrack'] = hsl(h, s * 0.9, page - 0.12)
    p['scrollbarTrack'] = hsl(h, s, page)
    p['scrollbarHandle'] = hsl(h, s * 0.6, page - 0.20)
    p['scrollbarHandleHover'] = hsl(h, s * 0.6, page - 0.30)
    p['scrollbarHandlePressed'] = hsl(h, s * 0.6, page - 0.42)
    p['foreground'] = ink
    p['panelForeground'] = ink
    p['accentForeground'] = mix(ink, '#000000', 0.25)
    p['panelAccentForeground'] = p['accentForeground']
    p['mutedForeground'] = darken_to(hsl(h, min(0.18, s * 0.6), 0.46), p['appBackground'], 4.6)
    p['primary'] = primary
    # White labels on the accent, as long as they stay readable (3:1, the buttons' bold labels).
    p['primaryForeground'] = spec.get('primaryFg') or ('#FFFFFF' if contrast('#FFFFFF', primary) >= 3.0
                                                       else readable_on(primary, dark=ink, light='#FFFFFF'))
    p['accentOnPanel'] = darken_to(primary, '#FFFFFF', 4.5)
    p['searchHighlight'] = alpha(primary, 0.24)
    p['panelSecondaryBg'] = mix('#FFFFFF', primary, 0.08)
    p['panelSecondaryBorder'] = mix('#FFFFFF', primary, 0.38)
    p['panelSecondaryForeground'] = darken_to(primary, mix('#FFFFFF', primary, 0.08), 4.5)
    p['exportGradientTop'] = primary
    p['exportGradientBottom'] = end
    p['exportGlow'] = spec.get('glow', end)
    p['snapGuide'] = spec.get('glow', end)
    p['transitionOverlap'] = spec.get('glow', end)
    # The video area stays dark in light themes: pictures are judged against dark grey.
    p['clipVideoPlaceholder'] = hsl(h, min(0.2, s), 0.20)
    p['previewLetterbox'] = hsl(h, min(0.2, s), 0.11)
    p['textStylePreviewBg'] = hsl(h, min(0.2, s), 0.13)
    p['textStylePreviewBorder'] = hsl(h, min(0.2, s), 0.24)
    return p


PREMIUM_COMPONENTS = None


def premium_base():
    with open(os.path.join(BUNDLED, 'dafin-premium/theme.json')) as f:
        return json.load(f)


def write_theme(folder, doc, skin='dafin-premium'):
    path = os.path.join(BUNDLED, folder)
    os.makedirs(path, exist_ok=True)
    with open(os.path.join(path, 'theme.json'), 'w') as f:
        json.dump(doc, f, indent=2)
        f.write('\n')
    if skin:
        with open(os.path.join(path, 'skin'), 'w') as f:
            f.write(skin + '\n')


def check(name, p):
    issues = []
    for surf in ('panelBackground', 'appBackground', 'raisedBackground'):
        if contrast(p['foreground'], p[surf]) < 7:
            issues.append('fg/%s %.1f' % (surf, contrast(p['foreground'], p[surf])))
        if contrast(p['mutedForeground'], p[surf]) < 4.5:
            issues.append('muted/%s %.1f' % (surf, contrast(p['mutedForeground'], p[surf])))
    if contrast(p['primaryForeground'], p['primary']) < 4.5:
        issues.append('primaryFg %.1f' % contrast(p['primaryForeground'], p['primary']))
    if contrast(p['accentOnPanel'], p['panelBackground']) < 3:
        issues.append('accentOnPanel %.1f' % contrast(p['accentOnPanel'], p['panelBackground']))
    print('%-34s %s' % (name, ', '.join(issues) if issues else 'ok'))


def main():
    base = premium_base()
    entries = []
    for spec in DARK:
        name = 'dafin-premium-' + spec['id']
        p = dark_palette(spec)
        check(name, p)
        doc = {
            'name': name, 'schemaVersion': 1, 'extends': 'dafin-premium', 'variant': 'dark',
            'palette': p,
            'semantic': {'focusRing': spec.get('focus', p['exportGlow'])},
        }
        write_theme(name, doc)
        entries.append(dict(id=name, label=spec['label'], variant='dark'))

    for spec in LIGHT:
        p = light_palette(spec)
        if spec.get('base'):
            name = 'dafin-premium-light'
            check(name, p)
            # Extends the light built-in, so every token Premium does not set is a light one,
            # and carries Premium's shape: radii, spacing, rounded menus and its own title bar.
            doc = {
                'name': name, 'schemaVersion': 1, 'extends': 'light', 'variant': 'light',
                'palette': dict(p, clipText='#C08A1E', clipAudio='#1FA374', clipGraphic='#8452D1',
                                clipEffect='#2F6FD0'),
                'semantic': {'surface': {'raised': '$palette.raisedBackground'},
                             'focusRing': spec.get('focus', p['exportGlow'])},
                'components': base['components'],
                'metrics': base['metrics'],
                'window': base['window'],
            }
        else:
            name = 'dafin-premium-' + spec['id']
            check(name, p)
            doc = {
                'name': name, 'schemaVersion': 1, 'extends': 'dafin-premium-light', 'variant': 'light',
                'palette': p,
                'semantic': {'focusRing': spec.get('focus', p['exportGlow'])},
            }
        write_theme(name, doc)
        entries.append(dict(id=name, label=spec['label'], variant='light'))
    print(len(entries), 'Premium colour themes written; catalog.json lists them (edit it by hand for a new one).')


if __name__ == '__main__':
    main()
