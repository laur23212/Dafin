# Pilot keyframe camera, bend and thickness, 360° / 180° / VR video

A Dafin original. The helicopter button beside **Video Scopes** (or **Alt+P**) turns the main preview
into a 3D flight. You fly the scene camera, or any title, picture, video or model, through the scene
with game-style controls, and key it as you go. **Esc**, **Done** or the button again finishes. The
picture stays where you flew, and the preview is the normal 2D preview again.

The same machinery opens 360° and 180° video, VR (stereo) video and 360° export. Titles placed in
a 360° video are cards in the world, never pixels pasted onto a stretched panorama. They look
normal in the preview, and normal again in any 360° player after export.

Status: **implemented, not compiled here**. This chat's machine has no Qt, and package installs
were blocked. The flight, bend, sky-format and navigator maths are plain C++ in their own files.
Their tests (`tests/tst_pilotflight.cpp`, 8,671 checks, GLSL included) pass here with g++ and clang,
with `-Werror` and with ASan/UBSan. The rest (compositor, controller, QML, MCP and the Qt test in
`tst_mcp.cpp`) was written against the existing code's real signatures and reviewed line by line,
but has not been built. **Build it and run `ctest` before pushing.**

## Flying (the Pilot overlay)

| Input | Camera | A clip being flown |
|---|---|---|
| W / S | forward / back on the **level heading** (looking down never dives) | farther / nearer, along the camera's heading |
| A / D | left / right, level | left / right as seen from the camera |
| E / Q (Page Up / Down, C) | straight up / down | up / down |
| drag on empty space, middle-drag anywhere | look around, grabbing the picture like a 360° video player (the **invert** setting gives game-style look) | the camera looks around (the clip stays picked) |
| drag on the clip | — | the chosen element tool: Move, Depth, Turn, Skew or Bend (below) |
| Shift+drag / Ctrl+drag an edge | — | turn and tilt / skew by that edge |
| right-drag / Shift+right-drag | — | bend across and along / twist |
| wheel / + − | zoom the lens (6–600 mm) | over the clip: pull it nearer (up) / push it away (down); elsewhere the lens |
| Ctrl+wheel / Alt+wheel | — / speed | size / speed |
| [ ] | — | thinner / thicker |
| Shift / Alt held | 4× faster / ¼ speed | same |
| K, Enter, Alt+K | key at the playhead, then move the playhead on (**After a key**: stay, +0.5, +1, +2, +5 s) | same |
| R | revert the moves not keyed yet | same |
| Tab | fly the selected clip | back to the camera |
| click | fly the clip under the pointer | on empty space: back to the camera |
| 1–5 | — | element tool: Move, Depth, Turn, Skew, Bend |
| G, then a click | — | stick it onto the element clicked |
| H, ?, F1 | every control, grouped (Esc closes) | same |
| M | Camera moves: preset shots written as keys (below) | same |
| P (moves open) | preview the move | same |
| F | — | bring it here: the middle of the view, facing the camera, one lens-length away (same size as on the flat canvas) |
| Space | play / pause (not captured) | |

**Helicopter** mode (the default) keeps W/S level and E/Q vertical. **Free** mode flies where you
look. Turning never moves the eye, and the pitch stops at ±89°. Yaw is never wrapped, so keys a full
turn apart spin a full turn.

**Unkeyed is preview-only.** A move shows in the preview through `RenderOptions::Pilot` (camera
stream only, never export) and touches nothing in the project until **K**. The HUD says "not keyed".
Scrubbing or playing re-reads whatever has not been moved, so you see the animation. Something moved
and not keyed stays where you left it.

**Keying** writes every channel it flies: eye x/y/z and turn for a camera (the lens only when zoomed;
a camera that aims at a target gets its point of interest moved, turn offsets 0), and position,
depth and turn for a clip (size when scaled; bend, twist and thickness once they are in play). A
key is forced, like Alt+K, and is one undo step. Without a camera, the first key adds one over the
whole timeline. Without a clip under the playhead on the camera track, it fills the gap. The
selection is kept. The playhead then moves on by **After a key**, clamped inside the keyed clip.
So "go left, K, go right, K, go down, K" is a three-key move, as normal keyframing would make it.

**Finishing** (Esc, Done, the button, Alt+P) keeps unkeyed moves the way an edit would: as keys
where the value is animated, as the value where it is not. That is one undo step, "Pilot: keep the
view". Switching the pilot from one clip to another keeps the first clip's unkeyed moves the same
way.

**Record flight** (the ● button): press Space and fly. Every frame's pose is sampled. When the
playback stops, the flight becomes the fewest linear keys that reproduce it within 1 px and 0.25°
(`reduceFlight`, Ramer–Douglas–Peucker over time, at most 240 keys). One undo step.

The path dots on the preview are the camera's keyed eye positions seen from where you are. The
current key is filled.

## Element tools: move, depth, skew, stick, arrange

A click picks a title, picture, video or model (a dashed outline shows it), and a toolbar over the
Pilot's controls says what a drag on it does. Clicking empty space flies the camera again. Every
move is preview-only until **K**, like the rest of the Pilot.

- **1 Move**: the element slides across the view at its own distance from the camera, so the
  point grabbed stays under the pointer (`dragObjectAcross`).
- **2 Depth**: dragging up pushes it away and dragging down pulls it toward the camera, along the
  line of sight, so it stays where it is on screen and only gets smaller or bigger (`pushObject`,
  1.15× the distance a step, never nearer than a twentieth of the lens). The wheel over the
  element does the same with any tool, and so do the two zoom buttons in the toolbar.
- **3 Turn** (or Shift+drag): turn and tilt, as the old drag did.
- **4 Skew** (or Ctrl+drag an edge with any tool): the edge nearest the pointer slides along
  itself and the opposite edge stays put, as an image editor's skew handle does (`skewByEdge`).
  Keyframable clip tracks `skewX` and `skewY` (degrees, ±80), in the Transform 3D inspector and over
  MCP. The skew is a shear in the clip's own plane about its anchor, applied before the turn
  (`ClipPose3d::skewX/Y`, `ClipTransform3d.cpp`), so every path that places a clip (the GPU quad,
  bend grid, thickness slices, handles, hit tests, the camera) has it. A skewed clip is drawn
  through the 3D path, like a bent one. "Unskew" in the toolbar squares it again.
- **5 Bend** (or right-drag): bend, Shift twists.
- **Stick onto…** (G, then a click): the element lies flat on the other element under the click,
  at that spot, with that element's turn and 2 px in front of it so they never fight over depth
  (`stickOnto`; the spot is found by inverting the target's projected quad). Key it there with K,
  fly it elsewhere, stick it onto a second element and key again: an arrow that leaves one video
  and lands on another. It does not follow the target if the target moves later.
- **Bring here** (F): the middle of the view, facing you.

**Dropping media while the camera looks elsewhere.** With the Pilot on, or under a camera clip,
media dropped on the preview no longer lands on the original canvas plane (where it covered the
first video). It is placed in front of the camera, facing it and upright to the view: a video
fills the view as it would fill the flat frame, a sticker, shape, emoji or title sits under the
drop point (`placeInView`, one lens-length away, so it keeps its flat size). The add and the
placement are one undo step. With the camera at rest this is exactly the flat placement, so
nothing changes for projects without a moved camera. Media dropped on the **timeline** still
lands on the canvas plane: pick it in the Pilot and press F.

**Arrange** (two or more clips selected, flying the camera): lays them out round the camera as one
undo step (`arrange`): **Tunnel** (the inside of a corridor ahead, left wall, right wall, ceiling,
floor, then the next slot; as wide as the widest clip and as tall as the tallest; ceiling and floor
read upright when you look up or down), **Ring** (a level circle round you, each facing you),
**Wall** (a grid pushed back until it fills the view) and **Row** (one behind the other ahead).
Fly in with W. The values are written as an edit writes them (keys where animated).

**Readable controls.** The bars wrap to the picture's width, the line of keys is short, and
**? All controls** (or H) opens every control in four groups, scrolling in a small preview.

Known limits: the element tools treat the clip's centre as its pivot (a clip with an anchor set
moves about its centre here); the 2D transform handles follow a skewed clip's outline but resize
it in its unskewed axes; the 3D view's gizmo ignores skew; `turnFacing` and `pinHere` can differ
by the in-plane turn for a view that is both turned and tilted (pin keeps its old maths).

## Camera moves: preset drone, FPV and handheld shots

**Camera moves** (the chip in the Pilot's bar, or **M**) opens a menu of shots that drone, FPV and
gimbal operators fly by hand. Pick one, pick what it is about, set how far and how long, **Preview**
(P) and **Add move**. The move is written as ordinary camera keys from the playhead, in one undo
step, so every key can be dragged, eased or deleted afterwards like any other. It starts where the
Pilot's camera is: fly there first (or key it), then add the move. Keys already on the channels a
move writes, inside its time, are replaced, so adding it again with other settings swaps it
rather than piling keys up. Keys before and after it stay.

| Group | Move | What it does | Settings |
|---|---|---|---|
| Drone | Orbit | circles the subject at the same distance and height, looking at it | turn (°), direction |
| | Orbit hand-off | orbits one subject and flows into an orbit of a second, without stopping (the "infinite orbit") | turn, direction; needs a second subject |
| | Spiral up | an orbit that climbs: a helix | turn, climb, direction |
| | Parallax | slides sideways while turning to keep the subject centred, so the background slides past it | slide, direction |
| | Dronie | backs away and rises, keeping the subject framed | back, up |
| | Reverse reveal | flies backward and up on the same heading, uncovering what was behind | back, up |
| | Forward, tilt up | flies forward looking down, tilting up to the horizon | forward, start tilt |
| | Pan reveal | turns on the spot, with an optional drift forward | turn, drift, direction |
| | Tracking shot | follows a moving subject at the same offset, optionally sliding alongside | slide, direction |
| | Fly over | flies at the subject and over it, looking down on it, then tilts up to what lies beyond | past it, above it |
| | Top-down rise | straight down over the subject, rising and slowly spinning (the "rocket") | climb, spin, direction |
| | Boom (crane) | straight up or down, tilting to keep the subject | height, up/down |
| | Push in / Pull out | toward / away from the subject along the line of sight | closer by / farther by |
| | Dolly zoom | moves and zooms against each other: the subject keeps its size while the world stretches (the "vertigo" shot) | move by, forward + zoom out / back + zoom in |
| FPV | FPV route | a fast, banked flight along a smooth path through points you click (or a swoop past the subject) | bank, camera tilt, direction |
| | FPV dive | dives off an edge and pulls out level | forward, drop |
| Handheld | Ninja walk | a slow gliding walk forward (knees bent, heel to toe) with only a breath of float | distance (m), float |
| | Arc | a short gimbal arc round the subject with a gentle push in | arc (°), push in |
| | Whip pan | a very fast turn, still at both ends: cut on the blur | turn, direction |

Every move also has a length (seconds) and a **feel**: Smooth (eases in and out, the default),
Steady, Ease in, Ease out. Distances are fractions of the start distance to the subject (shown in
metres too, at Dafin's 100 px a metre), so a move looks the same in any scene size.

**The subject.** "Pick", then click a title, video, picture or model (the spot clicked on it is the
subject, and it is followed if the clip moves, so an orbit circles a moving car), or a spot in the
picture (where the ray meets the canvas plane). Without a pick the subject is the clip being flown,
else the selected clip, else the middle of the view a lens-length ahead. The orbit hand-off's second
subject is picked the same way. **FPV route**: "Add points", then click the points to fly through in
order (drag still looks around, so you can turn to place points out of view); Esc stops adding.

**Seeing it first.** The menu shows the move in two small views, **from above** (the start's
heading up) and **from the side** (heading to the right, up up), with the subjects, route points,
the keys and a triangle where the camera starts (`moveMap`). They matter because the camera often
sees its own move edge-on: an orbit at the camera's height lies on the horizon. The path is also
drawn over the picture (the line where the camera flies, white dots where its keys land, a ring on
the subject, numbered route points). **Preview** (P) flies it in real time with the timeline running, then puts the view and the
playhead back; any key or click stops it. Nothing is written until **Add move**.

**How the keys are made.** Each move is planned as a pose for every frame (twice the project's frame
rate), then cut down to the fewest linear keys that reproduce it within 1 px of the eye and a
quarter of a degree of the turn (`reduceFlight`, as Record flight keys a flight), at most 240 (the
walk: 20 a second, at 0.15 px, since its float is a few px). A move that aims at a subject keys the
turn to look exactly at it on every frame. The dolly zoom keys the lens so that lens / distance
never changes (the subject's size is exact, not approximate), stopping where the lens reaches 6 mm
or 600 mm. The FPV route banks with the turn (roll follows how fast the heading turns, smoothed;
right turns dip the right side) and keys the roll. A move longer than the camera clip is sped up to
end with it, and the message says so. Without a camera, one is added over the timeline.

Things a drone does that Dafin did not do by hand before, and does now: an exact dolly zoom (the
lens tied to the distance), a banked FPV flight along a smooth path through clicked points
(centripetal Catmull-Rom walked at an even speed), an orbit that hands off from one subject to
another, and any orbit, push or track round a subject that is itself animated.

Known limits: a subject is followed by its layout centre (a parented clip is followed as its own
keys move it, not its parent's); a camera with Follow › Keep it in view keeps aiming at that clip,
so a move's turns are overridden (the message says so); the FPV route's first frame looks along the
path, which can turn the view at the start; the preview draws at most 30 frames a second and seeks
the timeline as it goes. MCP: `pilot_move` (see `docs/MCP.md`).

## Draw path: your own flight, drawn from any angle

**Draw path** (Camera moves › Draw) is a move you draw yourself. The path starts at the shot's
camera (fly it there in the Shot view) and passes through the points you place, on a smooth curve
(centripetal Catmull-Rom, flown at an even speed, eased by the move's feel).

**Draw from** a view: **Shot** (through the camera itself), **Top** (from above, the shot's heading
up the screen: the easiest view to draw in), **Side** (from the right: heights), **Front** (from
ahead, looking back at the start) or **Free** (fly that view with W A S D, drag and the wheel).
Top, Side and Front are framed round the path, its start and the subject; drag on empty picture
pans them, the wheel moves nearer or farther, the target button frames again. Only the preview
changes: the shot's camera, and so the path's start, stay where they are. Flying in a framed view
turns it into Free. Closing the menu, picking another move or leaving the Pilot goes back to the
shot.

**Points**: a click adds a point at the end; a click on the line inserts one there; dragging a point
moves it, **Shift**+drag moves it straight up and down; **Delete** removes the picked one; the menu
has Delete and Clear. **Freehand**: drag to sketch the whole path in one stroke; it becomes the few
points that keep its shape (within a fiftieth of the stroke, at most 24), which you can then drag.
Where a click lands: from above, on the level through the picked (or last) point; from any other
view, on the plane square to the view through it (drawing on glass at that point's depth), so a
new point carries on at the depth or height of the last one. A picked point's height can also be
set in metres above the start.

**The camera looks**: **Along the path** (where it flies, banking into turns; bank and camera tilt
settings), **At a subject** (picked as for the other moves; framed the whole way), **Fixed** (the
start's heading, like a dolly on rails) or **Per point**: a point can have its own look (turn and
tilt sliders, or **Aim at…** and click what it should look at), points without one look along the
path, and the look blends between points (smoothly, the short way round). The picture shows each
point with a short tick where the camera looks as it passes, and the start with its look.

Written like the other moves (fewest linear keys within 1 px / 0.25°, one undo step, replacing keys
in the move's time). MCP: `pilot_move` with `move: "path"`, `points` (world `{x, y, z, yaw, pitch}`
or canvas `{x, y}`) and `look`.

## Bend, twist, thickness (any title, picture or video)

Keyframable clip tracks `bendH`, `bendV`, `twist` (degrees) and `thickness` (px), saved only when
set. They are in the Transform 3D inspector, in Pilot (right-drag, [ ]) and over MCP.

- **Bend** wraps the card's width round a vertical axis (`bendH`; + curls the side edges toward the
  viewer, 360° closes a cylinder) or its height round a horizontal one (`bendV`). Lengths along the
  card are kept and the centre stays put.
- **Twist** turns each row about the vertical centre line, top against bottom (a wrung ribbon).
- **Thickness** extrudes the card into a solid slab: it is drawn again behind its face in slices
  along its own normal, shaded darker toward the back, far to near as the eye sees them. It reads
  as a 3D object, in stereo too.

A bent or thick card is drawn through the 3D path even when it is not a 3D layer, so it has
perspective. The GPU draws a bent card as a grid (`CardBend::bendGridSize`, about 3° of arc a cell)
with `bendVertexShader()`. The bend function is one GLSL body (`CardBendGlsl.h`) that the native
test compiles as C++ and checks against `bendCardPoint`, so the shader cannot drift from the maths.
Known limits: a relief (depth effect) clip ignores bend; the transform handles and hit-testing stay
on the unbent plane; a non-normal blend mode draws the face without the thickness slices; the depth
occluder pass sees a bent card as flat.

## 360°, 180° and VR video

A picture or video switched to **360° sky** (Transform tab) now has a format (`Clip::skyProjection`,
`skyStereo`, `skyStereoSwap`, `skyView`; `SkyFormat.h`):

- **Projection**: 360° (2:1 per eye), or 180° (VR180, the front half; nothing behind).
- **VR layout**: mono, top-bottom (left eye on top) or side-by-side (left eye on the left), with
  *right eye stored first* for files that swap them.
- **VR view**: **Merged** (one normal picture, as a flat 360° player shows VR; the default),
  **Both eyes** (each eye's view side by side, each half centred like a headset's screen, with a
  hairline between), Left, Right, or **Red/cyan** 3D.

Switching a clip to a sky the first time reads its tags through the probe: FFmpeg's
`AV_PKT_DATA_SPHERICAL` (an equirectangular tile with bounds is how VR180 reads) and
`AV_PKT_DATA_STEREO3D`. Without tags, it guesses from the size: 2:1 is 360° mono, 1:1 is 360°
top-bottom, 4:1 is 360° side-by-side. A 2:1 file could also be VR180 side-by-side, and only its
tags can tell; the inspector lets you correct it.

The sky is looked up per pixel from the camera's view (it was already). So in Pilot, dragging turns
you around **inside** the video and the wheel zooms, like a 360° player. Titles and clips are cards
in the same world, so they stay where you put them as you look around.

## 360° output (export a 360° / 180° / VR video)

**Video › Output**: Flat video (what the camera sees, the default), **360° video** or **180° video
(VR180)**, then optionally **VR stereo** top-bottom or side-by-side with an **eye distance** (64 mm
default, on Dafin's 3D scale of 100 px per metre). Choosing one also resizes the frame to the shape
it needs (2:1 per eye for 360°, 1:1 for 180°), keeping its width. Saved as `panorama`,
`panoramaStereo` and `eyeDistance`, and only when set.

The export then writes each frame as an equirectangular panorama of the world round the scene
camera's **eye**. It is **world-aligned**: the file's front is the world's +Z, as a 360° source
video's is. Where the camera *looks* only affects the preview, so looking around and zooming while
editing can never re-aim the export.

How: `buildPanoramaScene` builds six ordinary scenes, each seen through a 90° camera (front, right,
back, left, up, down; a 180° frame skips the back). They are drawn 4 px wider than 90° so the
stitch never reads a clamped edge. `composePanorama` looks up every output pixel by direction in
the face that sees it. Because each face is an ordinary perspective render, a title comes out as
the exact inverse of a 360° player's warp, and it looks normal when played back. Effects,
adjustments, masks, models and occlusion all work per face. Known limit: a canvas-wide *spatial*
effect (a blur adjustment over everything) can show a faint seam at face edges, while colour
grades are seamless.

**VR stereo**: `buildStereoScene` renders each eye as a whole scene from its own position. The eyes
stand ±eyeDistance/2 along the view's right; for panorama faces, along each face's own right. The
point of interest moves too, so the eyes never toe in. A VR sky shows that eye's half. A title 3 m
away therefore has real parallax and sits *in* the scene rather than flat on the picture. This is
per-face omnidirectional stereo: correct across each face, with the disparity changing at face
seams and none straight up or down. That is standard for cube-based ODS. Keep titles nearer than
whatever in the video they overlap, or the depth cues fight. The Pilot HUD shows a flown clip's
distance and warns under 0.5 m when the scene is VR.

The file gets Spherical Video V2 tags (`sv3d`/`st3d` in MP4/MOV at "unofficial" strictness, which
is set for these files only; Projection and StereoMode in Matroska/WebM), so YouTube and 360°
players recognise it (`attachPanoramaMetadata`, Exporter.cpp).

**Preview**: a 360° project's preview stays the camera's view (`RenderOptions::cameraView`), a normal
undistorted view to edit in, and the navigator looks around it (below). Pilot's **Flat 360° frame** chip shows the equirectangular frame the
export writes. Pilot's **VR** menu (both eyes, red/cyan) renders the whole scene per eye, titles
included, to check depth.

## The 360° / 180° / VR button (above the picture)

The options above were buried (Video › Output, the Transform tab, the Pilot HUD), so the bar above
the picture has a **360° / 180° / VR button right beside Video Scopes**. It opens a tiny menu:
**Flat video**, **360°**, **180°**, **VR 3D**. A pick does what the two places did by hand, as one
undo step:

- the project's output (`setProjectPanorama`, the frame given the shape the format needs, as Video ›
  Output does), so the 360° navigator and the exports follow;
- the selected video or picture (else the one under the playhead) is switched to a 360° sky with
  that projection; its VR layout is read from the file's tags the first time (`setClipSky`). Flat
  turns that sky off again.
- **VR 3D** is stereo on top of the projection: from a flat project it takes the wrapped video's
  projection, else VR180; the layout is the file's, else guessed from its shape (1:1 top-bottom and
  4:1 side-by-side for 360°, 1:2 and 2:1 for 180°), else top-bottom. A VR file picked as 360° or
  180° turns VR on too, so the menu and the picture agree.

While VR is on screen (a VR project, or a VR sky under the playhead: `pilotState.vr`, the Pilot
HUD's own test) a strip of two buttons appears **above the picture**: **Merged** (one normal
picture) and **Both eyes** (each eye's view side by side). They set `stereoPreview` 0 and 3, the
same property as the Pilot HUD's "VR" menu, so both always agree; preview only. The strip leaves
the picture's room alone when VR is off and in fullscreen, and the check is put back to merged when
VR goes away so it never stays on unseen.

## Looking around 360° video (the navigator)

Whenever there is 360° content at the playhead (a 360° or 180° project, or a 360° clip in a flat
one), the preview gets ways to look around **without leaving normal editing**. The picture stays an
ordinary, undistorted picture: titles keep their handles and move, scale and rotate as in any video.

- **Drag the picture** (empty picture, not a title) to look around, as in a 360° player or Google
  Maps: the picture follows the pointer. **Dragging a title still moves the title.** Shift or Ctrl
  drag still box-selects. The 360° clip itself no longer has a canvas box: it is drawn at infinity
  all round, so a box at the canvas plane meant nothing and swallowed every click (its heading is
  still the inspector's Rotation).
- **Alt + drag** looks from anywhere, even with the pointer on a title (it never moves or selects
  the title). Many Linux desktops move the window on Alt + drag before the app sees it; the
  controls sheet says so there and points to middle-drag.
- **Middle-drag** looks from anywhere too, while the preview is at fit. Zoomed in (Ctrl+wheel),
  middle-drag pans as before.
- **The wheel, or Alt + wheel,** zooms the view (the lens); Ctrl+wheel still zooms the preview
  itself. With Alt held some platforms turn the wheel sideways, so either axis counts.
- Over empty 360° picture the pointer is an **open hand** (a closed one while looking); over a
  title it stays the move cursor.
- While the picture **plays**, a left drag looks too (the clip handles are away then).
- **The navigator** sits in the picture's bottom-right corner (top right while the Pilot flies,
  clear of its deck): a **map** of the whole picture unrolled, front in the middle, with the view as
  a box (click or drag on it to look there) and the titles and clips at the playhead as dots (click
  one to face it and select it); a **look pad** (push the knob, faster the further it goes, slower
  when zoomed in); **arrows** (15° a click, hold to keep turning); a **zoom slider** with ± (field of
  view 10°..140°, the lens in mm in its tooltip); **Front** to face forward again; and a fold button
  that tucks it away to a small **360°** button with a compass needle. A small preview starts folded.
  Its buttons never take the keyboard, so the Pilot's keys keep working. Until the first look, its
  last line says how to look; after, it says what a look does here.
- No keyboard look: Alt+arrows were the obvious keys, but they already nudge clips and jump between
  edits.

So the controls can be found without reading anything else:

- **A hint across the top of the picture** names the three ways to look as key caps ("Drag the
  picture to look around · Alt + Drag to look, even over a title · Scroll to zoom · All controls ·
  ×"). Each one dims once it has been used (`PreviewController::view360Learned`, this session);
  when all three have been, the hint retires for good (`Preferences.view360HintVisible`, saved).
  Its × retires it too, and **Settings › Preview › Show how to look around 360° video** brings it
  back. It hides while the Pilot flies, which has its own help.
- **"?" on the navigator** (and the hint's "All controls") opens the full sheet: every gesture as
  key caps with what it does (drag, Alt + drag, middle-drag, scroll, drag a title, Shift + drag,
  Ctrl + scroll, the map, pad and arrows, Front), then what a look does in this project, and on
  Linux the window-manager note.
- Modifier names follow the platform (⌥ for Alt on a Mac, `Theme.platformShortcutText`).

What a look **means** depends on the project (`view360.kind`):

- **A 360° or 180° project: your view only** (`view`). The export is world-aligned and keeps every
  direction, so where the preview looks is the editor's own business: not saved, no undo steps, and
  the export never changes. The view sits on the scene camera as a *look-only* override
  (`RenderOptions::Pilot::lookOnly`): only the turn and lens are the view's; the eye still comes
  from the camera's keys at each frame's own time, so playback through an animated camera never
  lags. The overlays measure through the same camera (`PreviewController::sceneCamera`), so handles
  and clicks follow what you see: look right, and a title dragged there lands there, undistorted,
  and comes out undistorted in the export. Front goes back to the camera's own lens too. A 180°
  view stops at ±90°.
- **A flat project with a 360° clip: the camera's turn** (`camera`). Here where the camera looks is
  the shot, so a look turns the scene camera: shown live, then written when the gesture ends (or
  450 ms after the last wheel or arrow step) as **one undo step**, "Look around". Only the turn and
  lens that changed are written, never the eye, so a look cannot drop position keys on an animated
  camera (`pilotWriteCamera(..., lookOnly)`). With no camera yet, one is made over the whole
  timeline (in the same step). While the project plays, looking pauses (the navigator says so): a
  camera turn per frame would be a step per frame. A camera that aims at a clip it follows has no
  heading of its own, so only the zoom works (the navigator says that too).
- **While the Pilot flies: the Pilot's camera** (`pilot`), like its own drag; K keys it. In a 360°
  project a pilot that has not moved yet keeps looking with the view, so looking alone never makes a
  key, and the pilot starts from what is on screen.

Opening another project drops an unwritten look (and an unkeyed flight) instead of writing it into
the new one.

## MCP (toolbox `model3d`)

`pilot_camera {on, target, mode, advance, speed, stereoPreview, panoramaFrame}`,
`pilot_fly {forward, right, up, lookRight, lookUp, zoom, pin, bendH, bendV, twist, thickness}`,
`pilot_key {revert}`, `pilot_state` (read-only; with the path markers),
`set_sky_format {clip, projection, stereo, swap, view}`,
`set_project_panorama {mode, stereo, eyeDistance}`, `get_project_panorama` (read-only),
`set_view_360 {front, yaw, pitch, lookRight, lookUp, fov, zoom}` and `get_view_360` (read-only; with
the map's markers): the navigator, with the same meanings as above.
Bend, twist and thickness are also ordinary keyframe props (`bendH`, `bendV`, `twist`, `thickness`)
for `set_keyframe` and friends.

## Files

- Maths (no Qt, tested natively): `engine/render3d/scene/PilotFlight.*` (flight, and the
  navigator's map, lens and pad curve), `CardBend.*`, `CardBendGlsl.h`, `SkyFormat.*`;
  `tests/tst_pilotflight.cpp` (CTest `PilotFlight`).
- Render: `FrameCompositor.*` (pilot overrides, face/eye views, panorama and stereo scenes,
  bend/thickness/sky format on layers), `GpuCompositor.*` (bend shader and grid, thickness slices,
  sky v2 shader, `composePanorama`, `composeEyes`), `PlaybackEngine.*` and `CompositorService.cpp`
  (the preview's pilot / 360° view / stereo check).
- Model: `Clip.h` (bend, twist, thickness, sky format), `Project.*` (panorama, stereo, eye distance),
  their JSON, and every clip-track list (split, retime, paste, detach, keyframe maps).
- Camera moves: `engine/render3d/scene/CameraMoves.*` (the shots, the drawn path, the stroke
  simplifier and the catalogue, Qt-free; `tests/tst_cameramoves.cpp`),
  `ui/preview/PreviewControllerPilotMoves.cpp` (picks, plan, preview, apply),
  `ui/preview/PreviewControllerPilotPath.cpp` (Draw path: views, points, work planes, looks),
  `components/preview/PilotMovesMenu.qml` (the menu, the path and its handles), MCP `pilot_move`
  (`McpTest::pilotCameraMoves`).
- Controller: `ui/preview/PreviewControllerPilot.cpp` (+ `PreviewController.h`); Alt+P and Alt+K
  routing in `AppControllerTracks.cpp`; sky format and project panorama in
  `AppControllerScene3d.cpp`.
- Probe / export: `MediaProbe.*` (spherical and stereo tags), `Exporter.cpp` (360° tags).
- QML: `PreviewPanel.qml` (the button, the navigator), `components/preview/PilotOverlay.qml`,
  `components/preview/View360Navigator.qml`, `TransformOverlay.qml` (drag the picture to look),
  `modes/Preview2DMode.qml` (middle-drag, wheel, drag while playing), `PreviewToolHost.qml`,
  `Transform3dInspector.qml` (format, bend, thickness), `VideoSizeControls.qml` (Output),
  `shell/SettingsPreviewPage.qml` (the 360° hint switch).
- The 360° hint's saved switch: `app/editor/PreferencesController.*` (`ui/view360HintVisible`), and
  its search entry in `resources/search-index.json` (added by hand: `scripts/gen-search-index.py`
  currently stops on `AudioToolsSection.qml`, an older file with no search target).
- MCP: `McpCatalogExtendedOps.inl`, `McpDispatcherExtended.cpp`; Qt tests
  `McpTest::pilotAndPanoramaTools` and `McpTest::view360Tools`.
- The 360° / 180° / VR button and the Merged / Both eyes strip: `components/preview/ProjectionMenuButton.qml`,
  `components/preview/VrEyeBar.qml`, `PreviewPanel.qml` (QML only; not compiled or run where it was written).
