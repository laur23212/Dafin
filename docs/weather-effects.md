# Weather effects

Effects › **Weather** holds rain, storms, snow, fog, smog and a few other kinds of weather. Most
kinds come in several styles, from realistic to cartoon and retro. Each package is an ordinary GPU
effect package under `effects/weather_*` ([gpu-effects.md](gpu-effects.md)). Time comes from
`u_frameIndex / u_frameRate`, so preview, scrubbing and export land on the same drops. Sizes are
in frame heights, so a preview drawn at a lower resolution looks like the export.

## The effects

| Kind | Effect | Id | What it does |
|---|---|---|---|
| Rain | **Smart Rain** | `weather.smart_rain` | Reads the scene (below): distant rain hides behind near things, drops splash on the ground and on ledges, wet ground darkens and reflects the lamps as streaks, drops glint near lamps, mist grows with distance. Optional lightning is drawn only over the sky, so the bolt passes behind buildings |
| | Rain | `weather.rain` | Realistic layered rain, wind, mist, overcast mood |
| | Pixel Rain | `weather.rain_pixel` | Blocky 8-bit drops that move a whole pixel at a time, stair-step wind, block splashes; can pixelate the picture and reduce its colours |
| | Cartoon Rain | `weather.rain_cartoon` | Outlined teardrops with a shine, comic splash crowns on a ground line |
| | Neon Rain | `weather.rain_neon` | Glowing streaks in two neon colours, night grade, coloured wet reflections |
| | Rain on Lens | `weather.rain_lens` | Drops on the glass that refract the scene, run down in stops and starts and wipe the mist off the glass |
| Storm | Heavy Rain & Thunderstorm | `weather.thunderstorm` | Driving rain with gusts, storm clouds, lightning flashes with a forked bolt |
| Snow | **Smart Snow** | `weather.smart_snow` | Reads the scene: snow settles on the ground, roofs, ledges and shoulders, with a lip of snow on each ledge; distant flakes hide behind near things; haze grows with distance |
| | Snow | `weather.snow` | Realistic layered flakes, sway, wind, blizzard streaks |
| | Pixel Snow | `weather.snow_pixel` | Retro flakes in three block sizes |
| | Cartoon Snowflakes | `weather.snow_cartoon` | Outlined six-pointed flakes that spin and sway |
| | Bokeh Snow | `weather.snow_bokeh` | Large out-of-focus flakes that glow, dreamy softening |
| Fog | **Volumetric Fog** | `weather.volumetric_fog` | Fog with depth: marched through the scene, thicker with distance and near the ground, billowing as it drifts, lamps glow in it, light shafts come through gaps. Type: Fog, Mist, Smog or Dust |
| | Fog | `weather.fog` | Drifting fog banks, low-lying or a full veil |
| | Pixel Fog | `weather.fog_pixel` | Dithered retro fog in big pixels |
| | Smog | `weather.smog` | Brown haze along the horizon, dull colour, dimmed light, grit |
| Other | Hail | `weather.hail` | Pellets with motion blur that bounce off a ground line |
| | Heat Haze | `weather.heat_haze` | Rising shimmer that ripples the picture near the bottom |
| | Frost | `weather.frost` | Ice ferns growing over the glass from the edges, frosted blur |

Templates (Templates › **Weather**): Thunderstorm Night, Gentle Drizzle, Blizzard, Misty Morning,
City Smog, Retro Storm. They are stacks of the effects above with tuned settings.

## How the smart effects read the scene

The three smart packages share a scene analysis that runs on the GPU each frame. There is no
model and nothing to download. It uses three small passes before the effect itself:

1. `cols.frag`, at 1/10 size: for each column, it walks down from the top while the picture looks
   like open sky. Sky here is smooth (no fine texture) and either bluish, bright and pale, or dark
   and empty high in the frame (a night sky). The walk can start a little below the edge (a window
   frame) and follows smooth gradients (dusk). Three misses in a row end it, so a wire does not.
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
       open sky (ledges, roofs).
     - With depth: the depth normal facing up, and steps where the depth just above is farther.
3. `lights.frag`, at 1/8 size: glow around lights, and the vertical streaks that wet ground
   reflects under each light.

The final pass upsamples the scene buffer with a joint-bilateral filter guided by the picture, so
occlusion, wet ground and snow stop at real edges. Rain and snow fall in four depth layers, and a
layer only shows where the scene is farther away than it. Volumetric Fog adds `march.frag` at half
size: a camera one unit above flat ground, level, with the horizon where the analysis found it.
It marches 18 steps of 3D noise with height falloff to the scene distance, and never below the
ground.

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
