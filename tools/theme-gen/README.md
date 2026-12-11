# Theme generators (Dafin Premium)

Python 3, standard library only (Pillow for `preview.py`). Run from anywhere; paths are taken from
this folder.

| script | what it does |
|---|---|
| `gen_palettes.py` | Writes the Dafin Premium colour themes (`dafin-premium-*` palettes and `dafin-premium-light`) from a few numbers each: surface hue and saturation, accent and gradient end. Prints a contrast check (text 7:1, muted 4.5:1, accent label 3:1 or better). Ocean Depth, Deep Sea, Glacier Blue and `dafin-premium` itself are hand-made and not touched. |
| `gen_skins.py` | Writes the Premium persona QML themes (`dafin-premium-qml-*`): theme.json and 18 slot files each. Shared shapes are in `skin_common.py`; each theme's start screen, progress bar, slider handle and switch knob are in `gen_skins.py`. |
| `qmllint_lite.py <folders>` | Structural check of theme QML without Qt: brackets, ids, references, `Theme.*` names, element types, delegates that read `index`. Not a compiler. |
| `preview.py <bundled dir> <out.jpg> <id,id,...> [columns]` | A contact sheet of mock editor windows in each theme's colours. |

Rules the palettes follow (why some older ones looked smoke-stained): dark surfaces are cool-tinted
(hue 160-290) or near-neutral graphite; a warm accent (gold, copper, orange, red) goes on neutral
graphite, never on a warm-tinted dark surface, which reads as brown.

Change a theme by editing its entry here and running the script again, rather than editing the
generated files. A new theme also needs an entry in `resources/themes/bundled/catalog.json`
(`family` `premium`, `kind` `color` or `qml`) and the counts in `tst_thememanager`.
