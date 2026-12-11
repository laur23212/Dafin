"""Small colour helpers shared by the theme generators."""
import colorsys


def hex_to_rgb(h):
    h = h.lstrip('#')
    if len(h) == 8:
        h = h[2:]
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def rgb_to_hex(rgb):
    return '#' + ''.join('%02X' % max(0, min(255, round(c * 255))) for c in rgb)


def hsl(h, s, l):
    """h in degrees, s and l in 0..1."""
    r, g, b = colorsys.hls_to_rgb((h % 360) / 360.0, l, s)
    return rgb_to_hex((r, g, b))


def to_hsl(hexcol):
    r, g, b = hex_to_rgb(hexcol)
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    return h * 360, s, l


def mix(a, b, t):
    ra, rb = hex_to_rgb(a), hex_to_rgb(b)
    return rgb_to_hex(tuple(x + (y - x) * t for x, y in zip(ra, rb)))


def lum(hexcol):
    def ch(c):
        return c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    r, g, b = (ch(c) for c in hex_to_rgb(hexcol))
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(a, b):
    la, lb = lum(a), lum(b)
    if la < lb:
        la, lb = lb, la
    return (la + 0.05) / (lb + 0.05)


def alpha(hexcol, a):
    """Qt #AARRGGBB."""
    return '#%02X' % round(a * 255) + hexcol.lstrip('#')[-6:].upper()


def darken_to(fg, bg, target=4.5):
    """Darken (or lighten on dark bg) fg until it reaches target contrast on bg."""
    h, s, l = to_hsl(fg)
    dark_bg = lum(bg) < 0.2
    col = fg
    for _ in range(100):
        if contrast(col, bg) >= target:
            return col
        l = l + 0.01 if dark_bg else l - 0.01
        if l <= 0 or l >= 1:
            break
        col = hsl(h, s, l)
    return col


def readable_on(bg, dark='#0B1020', light='#FFFFFF'):
    return dark if contrast(dark, bg) >= contrast(light, bg) else light
