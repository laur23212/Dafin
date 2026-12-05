# face-effects: Dafin's face effects, and a way to see them without building Dafin

The funny face, makeup and camera effects in `effects/` (Big Mouth, Crying Face, Eyes & Mouth
Cutout, Long Nose, Moustache & Beard, Anime Eyes, Makeup, Mewing, Tiny Face, Jelly Face, Heart Eyes,
Retro Digicam, Camera Flash) are ordinary one-pass GPU packages. Nothing here is used by the app.

**`prelude.glsl`** starts every one of the face shaders: the face anchors, the face's own frame
(across from eye to eye, down toward the mouth, one unit = the distance between the eyes), the
magnify warp and noise. Each shader carries a copy between two marker lines. After changing it:

```
python3 -I tools/face-effects/sync_prelude.py
```

**`check_effect.py`** compiles a package with the machine's real GLSL compiler (Mesa through EGL,
so it runs headless) and draws it on the drawn test face from `tools/effectthumbs.cpp`, with its
exact anchors: straight, at two moments, and tilted on a wide frame. It fails when a face effect
changes the frame with no face tracked. `--thumbnail` writes the committed `thumbnail.webp` files.

```
python3 -I tools/face-effects/check_effect.py face_crying face_mustache --out check.png
python3 -I tools/face-effects/check_effect.py face_mustache --set style=3 --out goatee.png
python3 -I tools/face-effects/check_effect.py --thumbnail face_crying
```

Needs numpy, Pillow and Mesa's libEGL/libGL. A check here is not a check in Dafin: the drawn face
has thin lines for lips and nose, and the real tracker's anchors move from frame to frame.
