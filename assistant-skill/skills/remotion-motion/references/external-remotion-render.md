# Rendering in a real Remotion project, then finishing in Dafin

This is the last rung of the capability ladder. Use it only when Dafin cannot do the job natively and a generated SVG, Lottie or shape build would be unreasonable.

## When it is justified

- **Maps:** animated routes, markers, geographic flyovers (Mapbox, MapLibre, MapTiler, CesiumJS). Dafin has no map renderer.
- **Data-driven batches:** the same video for many rows of data (names, figures, cities), where building each one by hand in Dafin would take hours.
- **Dense data graphics:** charts with dozens of points, live layouts, counters that must show every intermediate value.
- **Real web UI:** a product's own React components, animated.

Not justified: titles, captions, lower thirds, simple charts with a handful of bars, light leaks, transitions, shapes. Dafin does those natively and keeps them editable (see the other references and `../../motion-graphics-recipes/SKILL.md`).

## Before anything is installed or run

1. **Ask the user.** Say what Dafin cannot do, what the Remotion route would produce, and that the result comes into Dafin as a rendered video that is no longer editable clip by clip. Wait for a yes.
2. **Licence.** Remotion is source-available, not open source. Its free licence covers individuals, teams of up to 3 people, eligible non-profits and evaluation; organisations of 4 or more need a paid company licence, and government or educational bodies need written permission. Tell the user this and point them to remotion.dev/docs/license; do not decide eligibility for them. Dafin does not bundle Remotion.
3. **Tools.** Dafin has no op that runs Node or a renderer. This route needs an agent with its own shell (for example Claude Code connected to Dafin over MCP) and Node on the user's machine. If the current assistant has no shell, give the user the steps instead.
4. **Keys and privacy.** Map providers need the user's own API key. Footage, frames and private data go nowhere the user did not agree to.

## Building it

- Create the project outside the Dafin project folder and install Remotion's own agent skills inside it (`npx remotion skills add`, or `npx skills add remotion-dev/skills`). Follow those skills for the React code: they are the authority there, not this file.
- Match Dafin's project: same fps, same width and height (read both from `inspect`), and a length that fits the slot it will fill.
- Render one element per file where you can (the map, the chart, the counter), not the whole scene, so Dafin can still move, retime, grade and cut each one.
- Seed every random value so a re-render is identical.

## Getting it into Dafin

- **Overlays with transparency:** render ProRes 4444 (`--codec=prores --prores-profile=4444 --pixel-format=yuva444p10le --image-format=png`) to a `.mov`. Dafin reads the alpha plane of ProRes 4444 and of VP9 WebM with alpha; WebM alpha depends on the build's libvpx, so ProRes is the safer choice.
- **Full-frame shots:** an ordinary H.264 or ProRes file at the project size.
- `import_media({paths})` with absolute paths, check `missing:[]`, place the clip, then `capture` over a bright and a dark part of the footage to confirm the background really is transparent.
- Name the clip after its source (`set_clip_name` or the bin name) and tell the user where the Remotion project lives, so it can be re-rendered later.

## Do not

- Do not route a Remotion OpenTimelineIO (`.otio`) export into Dafin. Dafin's OTIO reader exists in the source but the open path is switched off until the importers are fixed.
- Do not hand-write `.drift` project bytes from Remotion data. Build in Dafin with its ops, or import rendered media.
- Do not say the rendered part is editable in Dafin. Changing it means editing the Remotion project and rendering again; say so in the final summary.
