# Weather effects

Effects › **Weather** holds rain, storms, snow, fog, smog and a few other kinds of weather. Most
kinds come in several styles, from realistic to cartoon and retro. Each package is an ordinary GPU
effect package under `effects/weather_*` ([gpu-effects.md](gpu-effects.md)). Time comes from
`u_frameIndex / u_frameRate`, so preview, scrubbing and export land on the same drops. Sizes are
in frame heights, so a preview drawn at a lower resolution looks like the export.

## The effects

| Kind | Effect | Id | What it does |
|---|---|---|---|
| Rain | **Smart Rain** | `weather.smart_rain` | Reads the scene (below): distant rain hides behind near things, drops land as brief bursts of spray on the ground and on ledges (with faint ripples on near wet ground), wet ground darkens and reflects the lamps as streaks, drops glint near lamps, mist grows with distance. Optional lightning is drawn only over the sky, so the bolt passes behind buildings |
| | Rain | `weather.rain` | Realistic rain in four depth slices of thin motion-blurred streaks, wind, mist, overcast mood |
| | Pixel Rain | `weather.rain_pixel` | Pixel-art dashes (a bright head block, a tail fading in steps) that move a whole pixel at a time, stair-step wind, block splashes; can pixelate the picture and reduce its colours |
| | Cartoon Rain | `weather.rain_cartoon` | Outlined teardrops with a shine in two depths, speed lines on the near ones, comic splash crowns on a ground line |
| | Neon Rain | `weather.rain_neon` | Glowing streaks in two neon colours, night grade, coloured wet reflections |
| | Rain on Lens | `weather.rain_lens` | Drops on the glass that refract the scene, run down in stops and starts and wipe the mist off the glass |
| Storm | Heavy Rain & Thunderstorm | `weather.thunderstorm` | Driving rain with gusts, storm clouds, lightning flashes with a forked bolt |
| Snow | **Smart Snow** | `weather.smart_snow` | Reads the scene: snow settles on the ground, roofs, ledges and shoulders, with a lip of snow on each ledge; distant flakes hide behind near things; haze grows with distance |
| | Snow | `weather.snow` | Realistic flakes in five depth slices (many small far ones, a few soft near ones), sway, wind, blizzard streaks, snow haze |
| | Pixel Snow | `weather.snow_pixel` | Retro flakes in three block sizes |
| | Cartoon Snowflakes | `weather.snow_cartoon` | Outlined six-pointed flakes in three depths that spin and sway |
| | Bokeh Snow | `weather.snow_bokeh` | Snow close to a lens focused further away: a few large soft out-of-focus flakes in front (filled, feathered discs, not rings), sharp flakes behind; the discs glow where the scene's lights are. Dreamy softening |
| Fog | **Volumetric Fog** | `weather.volumetric_fog` | Fog with depth: marched through the scene, thicker with distance and near the ground, billowing as it drifts, lamps glow in it, light shafts come through gaps. Type: Fog, Mist, Smog or Dust |
| | Fog | `weather.fog` | Drifting fog banks that thicken towards the horizon, low-lying or a full veil, lit by the scene with halos around lamps |
| | Pixel Fog | `weather.fog_pixel` | Retro fog in flat bands with blocky edges, dithered only along the band edges |
| | Smog | `weather.smog` | Brown haze, thickest along the horizon and thin over the foreground, dull colour, dimmed light, grit |
| Other | Hail | `weather.hail` | Pellets in four depth slices, short bright dashes (a fast daylight shutter), that bounce off a ground line |
| | Heat Haze | `weather.heat_haze` | Rising shimmer that ripples the picture near the bottom |
| | Frost | `weather.frost` | Frost creeping over the glass from the edges and corners in irregular fronts: domains of needle crystals with bright spines, a frosted bloom, blur behind |

Templates (Templates › **Weather**): Thunderstorm Night, Gentle Drizzle, Blizzard, Misty Morning,
City Smog, Retro Storm. They are stacks of the effects above with tuned settings.

## How they look

The realistic effects follow what a camera records, not just where particles are:

- **Depth slices.** Rain, snow and hail fall in four to six slices. Far slices are small, dense,
  slow and faint; near slices are large, sparse, fast and soft. Sizes are in frame heights and a
  particle below a pixel wide keeps one pixel and dims instead, so a preview at a lower resolution
  looks like the export.
- **Motion blur.** Each flake or drop is drawn as the streak it makes during a 180-degree shutter
  (hail uses a shorter one: a fast daylight shutter). A longer streak spreads the same light, so
  it gets fainter, not brighter.
- **Lit by the scene.** A flake or drop shows the light around it: a wide average of the picture
  plus what stands well above it (lamps, windows). So it glows in front of a lamp, stays soft grey
  against a bright sky, and is dim on a dark night instead of a white dot. Fog, snow haze and the
  settled snow take the scene's light the same way.
- **No grey wash.** Overcast, storm and cold looks lower colour and brightness a little but keep
  contrast. Fog and mist thicken with distance (the horizon band) rather than covering the frame
  evenly.
- **Variety.** Every column of a slice falls at its own speed and each particle has its own size
  (more small ones than large) and brightness, so nothing lines up into a grid.

The shared helpers (hashes, noise, `flakeLayer`, `rainLayer`, `airLight`) are the same in every
package that has them; change them everywhere together.

## How the smart effects read the scene

The three smart packages share a scene analysis that runs on the GPU each frame. There is no
model and nothing to download. It uses three small passes before the effect itself:

1. `cols.frag`, at 1/10 size: for each column, it walks down from the top while the picture looks
   like open sky. Sky here is smooth (no fine texture, judged on small block averages, so film
   grain and compression noise do not count) and either bluish, bright and pale, or dark and empty
   high in the frame (a night sky). The walk can start a little below the edge (a window frame)
   and follows smooth gradients (dusk). Three misses in a row end it, so a wire does not. Where a
   column's sky ends is read as the median of seven columns two apart, so a few columns that stop
   early or run on do not notch the sky.
2. `analysis.frag`, at 1/4 size: writes the **scene buffer**:
   - `r` sky: smooth, and above its column's sky line.
   - `g` nearness: 0 far, 1 near.
     - Without depth, a pseudo-depth: the ground recedes to the horizon (the lowest sky line);
       things that look like the sky's colour are far (aerial perspective); things filling a
       column to the top edge are near.
     - With depth, the clip's estimated depth.
   - `b` light sources: very bright and darker on nearly all sides, so the edge of a bright sky is
     not a lamp.
   - `a` surfaces facing up.
     - Without depth: below the horizon and coloured like the ground (the most common colour
       along the bottom edge), less where vertical edges dominate (walls); plus top edges under
       open sky (ledges, roofs) where the picture really changes from the sky to the thing below
       (a sky that only darkens is not a ledge).
     - Skin is never a surface facing up, with or without depth, so no snow settles on faces and
       hands and no rain wets them.
     - With depth: the depth normal facing up, and steps where the depth just above is farther.
3. `lights.frag`, at 1/8 size: glow around lights, and the vertical streaks that wet ground
   reflects under each light.

The final pass upsamples the scene buffer with a joint-bilateral filter guided by the picture, so
occlusion, wet ground and snow stop at real edges. Rain falls in four depth slices and snow in five,
and a slice only shows where the scene is farther away than it. Snow caps form only on tops
flatter than about 60 degrees, not on the steep sides of a tree crown. Volumetric Fog adds `march.frag` at half
size: a camera one unit above flat ground, level, with the horizon where the analysis found it.
It marches 18 steps of 3D noise with height falloff to the scene distance, and never below the
ground. Open sky blends into the far distance gradually and the fog is upsampled with a wide
edge-aware filter, so a ragged sky line does not show as a ragged edge in the fog.

**Show what it sees** (Scene group) replaces the picture with the analysis: sky blue, near things
white, lights red, surfaces facing up green. Use it to see why a splash or a patch of snow landed
where it did.

## Depth is optional

The smart packages declare `"optional": "depth"` (see gpu-effects.md, *Optional depth*). They
work straight away from the picture alone. They are allowed on adjustment layers (the picture
there is everything beneath), run in low-spec mode, and show a hover preview. When the clip has
estimated depth (Properties › Effects › Depth › **Estimate depth**), they use it, and occlusion,
settling and fog distance follow the real geometry. **Use estimated depth** turns that off.

Without depth the analysis is a heuristic. It is best on outdoor shots with some open sky. It is
weakest on close-ups with no sky and on flat walls below the horizon, which can read as ground.

## Authoring notes

The packages are generated by a small script kept outside the repository, so each package
carries its own copy of the shared GLSL, as the loader requires. Editing a `.frag` by hand is fine.
Keep the helpers in step across the three smart packages when the analysis changes.
