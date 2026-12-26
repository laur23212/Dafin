<p align="center">
  <img width="100%" alt="Dafin: open-source video editor" src="docs/img/banner.jpg" />
</p>

<p align="center">
  <a href="https://github.com/laur23212/Dafin/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/laur23212/Dafin?label=release&color=2469e0" /></a>
  <img alt="Platform: Windows and Linux" src="https://img.shields.io/badge/platform-Windows%20%C2%B7%20Linux-3dbd6e" />
  <a href="LICENSE"><img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-1fb4ce" /></a>
</p>

<p align="center">
  <a href="https://github.com/laur23212/Dafin/releases/latest"><img alt="Download the Windows installer" src="https://img.shields.io/badge/%E2%AC%87%20Windows-Installer-2ea44f?style=for-the-badge&labelColor=555555" /></a>
  <a href="https://github.com/laur23212/Dafin/releases/latest"><img alt="Download the Windows portable ZIP" src="https://img.shields.io/badge/Windows-Portable%20ZIP-24292f?style=for-the-badge&labelColor=555555" /></a>
  <a href="https://github.com/laur23212/Dafin/releases/latest"><img alt="Download the Linux AppImage" src="https://img.shields.io/badge/%E2%AC%87%20Linux-AppImage-2ea44f?style=for-the-badge&labelColor=555555" /></a>
</p>

# Dafin

Dafin is an open-source video editor forked from Drift by CutWire Studios, developed by Laurențiu Lucaci using Claude and ChatGPT for code and asset generation.

While AI tools made this fork possible, Dafin is strictly human-directed—not "vibe-coded" or AI slop. This isn't a weekend project; it represents long-term, dedicated development driven by my experience as a YouTuber. My goal is to make Dafin the best editor it can be, and I plan to keep improving it for a long time to come. I hope you enjoy using it and find it valuable for your own projects!

![The Dafin editor with a travel video](docs/img/editor.webp)

*The Dafin editor: media library, properties, preview with video scopes, and a multi-track timeline*

Dafin (Romanian for the laurel tree, the leaf in the icon) is a video editor with a very large toolbox: over 350 effects, 150 transitions, hundreds of titles, thousands of stickers, 350+ sound effects, 3D, masks, tracking, AI tools, stock media and more, all built in and all free. It is built on Drift by CutWire Studios, whose engine supplies the compositor, timeline and export. Dafin adds its own workflow, interface and libraries on top. I have built on top with Claude (which was responsible for the coding) and with ChatGPT I generated the assets. They are not AI slop. I sat down with ChatGPT training it to generate good looking assets. I audited every step of the process. 

There is no subscription, no watermark and no account. Dafin is not affiliated with Wondershare (Filmora) or CutWire Studios or any other video editor. 

## Dafin Premium

Dafin looks like its own app. Dafin Premium, the default look, restyles everything: deep navy cards with rounded corners, a green-to-blue accent, its own title bar with the Dafin logo and matching minimize, maximize and close buttons, a rounder start screen, and rounded dialogs, Settings and menus. The progress bar is a green-to-blue fill with a soft shine that sweeps across it (and stands still when Windows animations are off).

![The same project in six themes: Ocean Depth, Violet Dusk, Ember Glow, Emerald Forest, Graphite Gold and Cherry Blossom](docs/img/themes.webp)

*The same project in six of the Premium colour themes*

- **Premium or Legacy**: pick a Style at the top of Settings › Appearance. Legacy is the classic dark-grey and teal look with the normal window frame.
- 112 bundled themes, 55 colour themes and 57 skins. 28 Premium colour themes share the Premium skin, such as Ocean Depth, Violet Dusk, Ember Glow, OLED Black and Midnight Indigo.
- **Animated skins that stop with Reduce motion**: Matrix Rain, Frutiger Aero Skies, Trinitron Broadcast, Kodachrome 1974, Vaporwave Sunset, Tokyo Neon Rain, Handheld DMG, Obsidian Gold, Glass Aurora, Deep Space Nebula and Northern Lights.
- **Make your own**: themes are plain folders of JSON and QML ([docs/theming.md](docs/theming.md)).

## What Dafin can do

### Titles and text

- **Hundreds of title styles in categories**: Basic, Animated, Cinematic, Lower thirds, Social & Creator, Captions, Neon & Glow, Retro & Vintage, Elegant, Kids & Playful, Gaming & Tech and more.
- Smart search that understands colours, font looks, motion, mood and use ("gold", "serif", "typewriter", "wedding").
- **Scene Titles**: titles with several actors (texts, plates, lines, traced routes, circles), each with its own timing and editable fields.
- Text looks with stacked fill, stroke, shadow, glow and extrude layers, and text animations such as String Blur, with timing you can type in milliseconds or seconds.
- Premiere .mogrt titles stay editable, with no Adobe software. Add your own title templates by dragging them onto the tab.
- **Speech to text**: automatic captions, plus editing by words, removing fillers and silences, and subtitles built from those timings.
- **Smart Keycaps**: show keyboard shortcuts on screen as real key shapes, great for tutorials.
- Scene Titles can use a camera, parenting, motion blur, masks and track mattes, and motion expressions, so a title can be a small animated scene.
- Google Fonts and your own fonts, with a text box that fits its text, justify and alignment, and editing text straight on the preview with a double-click.
- Letter scatter and letter-by-letter entrances, plus Filmora-style multi-element titles.

![Titles tab with categories, and the properties of the selected title](docs/img/titles.webp)

### Effects, looks and transitions

- 363 effects in groups such as Dreamy, Retro, Color, Restoration, Impact, Depth, Glitch, Weather, Funny, Artistic and Keying.
- 157 transitions (Geometric, Cinematic, Liquid, Glitch, Basic) with animation in and out presets, previewed on your own footage.
- Adjustable Wiggle effects, camera effects like Retro Digicam and Camera Flash, rain, storms, snow and fog, and funny face effects (Big Mouth, Heart Eyes, Moustache & Beard, Makeup and more) that follow the tracked face.
- **Looks**: 48 colour grades, including a Social set in the spirit of the most-used Instagram filters.
- Chroma key in one click, adjustment layers and effect stacks.
- **Smooth slow motion with frame interpolation**: Optical Flow, Frame Blending or Frame Sampling.
- Write your own effects, transitions and audio effects with GLSL shaders, and they show up under My Effects ([docs/custom-effects.md](docs/custom-effects.md)).
- **Split-screen templates**: built-in layouts that place your clips in cells, ready to fill. Add your own Lottie files, sounds and templates by dragging them onto a tab.
- Stabilization for shaky footage, freeze frames and GIFs that loop on the timeline.
- **Effect packs that follow you**: effects, transitions and audio effects from folders you link, with diagnostics when one fails to load.

![Effects tab, and Transitions tab with animation in and out presets](docs/img/effects-transitions.webp)

### Stickers, shapes and motion graphics

- Animated Lottie stickers and over 130 flat vector stickers in groups such as Warnings & Alerts, Speech Bubbles, Comic Emphasis, Celebrations, Stars & Sparkles, Progress & Loading, Stamps and Travel & Weather. A Favorites list keeps the ones you use.
- Emoji stickers, plus drag-in support for your own Lottie files.
- Shapes with a pen tool, arrows, lines and masks.
- A Motion Graphics workspace for building a reusable animated graphic with layers, expressions and a camera, then dropping it on the timeline as one clip.

<img alt="Stickers tab with grouped animated stickers" src="docs/img/stickers.webp" width="560" />

### Compositing, 3D and tracking

- Keyframes for position, scale, rotation, opacity and effect parameters, with curves you draw, and speed ramps.
- **Masks and motion tracking**: draw a mask, track it, blur or tint inside or outside it.
- **3D**: drag in a model, tilt and light clips in space and put a title behind the subject.
- **Pilot camera**: fly a 3D camera through the scene with game-style controls and key it as you go. The same machinery handles 360° and 180° video, VR video and 360° export.
- Cut out a subject with one click, add depth of field and lights that belong to the clip.
- Video Scopes (Parade, Waveform, Vectorscope, Histogram) under the preview.
- **Timeline tools**: snapping (hold Alt to bypass), markers with colours, a playhead scissors, gap handling, a History panel, adjustment layers, several timelines in tabs and workspaces you can switch between.
- Sync audio, proxy media for heavy footage and automatic preview quality.
- HDR pictures (.exr, .hdr) and opt-in HDR export.

### Audio

- 335 original Dafin Sound Effects that work offline (made by ChatGPT, royalty-free), in categories like Whooshes & Swooshes, Cinematic & Impacts, UI Clicks & Pops and Sci-Fi & Glitch.
- Loudness normalizing, beat markers, beat-synced effects and automatic ducking.
- **Volume dots**: click the volume line on a clip, add dots and drag them to shape the loudness without splitting the clip. Inspired by Cool Edit Pro.
- Audio effects such as chorus, echo and auto-pan, a master level meter and a vocal remover.

### Stock media

Free video, photos, music, sound effects, stickers, 3D models and title templates from Coverr, Pixabay, Wikimedia Commons, the Internet Archive, NASA, Openverse, Jamendo, Freesound, Iconify, GIPHY, DiceBear, Poly Pizza, Sketchfab, Poly Haven, museum and archive collections and Dafin's own library. Preview, download in one click and drag to the timeline. Add your own accounts in Settings › Asset Providers.

### AI, on your terms

- Local AI tools run on your computer, with no cloud, account or API key. Models can be installed on any drive, and Ollama and a built-in Qwen model work in the Agent window.
- **Agent access over MCP**: connect Claude Code, ChatGPT, Cursor or Codex and let an agent edit the open project. Agents can check their own work with reports for flash frames, clicks at cuts, captions and loudness, and verify an export for TikTok, Reels, Shorts or YouTube.
- **AI Fill**: mark a space on the timeline, describe what goes there and an animation is made for it.
- **Learn my style**: an optional Personal Taste Engine that learns how you edit. It is off by default and runs only when you ask.
- **AI tools that run locally**: auto captions, text-based editing (cut by editing the words), silence and filler-word removal, smart short clips, media auto-tagging and a vocal remover. They fall back to the CPU when no supported graphics card is found.
- A built-in AI Assist with editing knowledge for choosing takes, B-roll and sound accents, and safety gates that keep agents from doing damage.

Docs: [MCP and agent access](docs/MCP.md), [AI assistant](docs/assistant.md), [local AI](docs/local-ai.md).

### Projects, export and performance

- Export with YouTube, TikTok, Instagram and WhatsApp presets, NVIDIA, AMD and Intel GPU encoders with a CPU fallback, time remaining and a sound when it is done. Long exports run in their own process and carry on from the last finished part after a crash. They also let games and other programs go first.
- **Open other projects**: Premiere Pro .prproj and Filmora .wfp files open as a Dafin project. The originals are never changed.
- **ZIP projects**: a project and all its files in one portable .zip, and Dafin can browse any ZIP.
- Crash recovery and autosave that never overwrite an unanswered snapshot.
- **Built for big projects and normal PCs**: Dafin sizes its caches and undo depth to your computer, gives memory back when other programs need it and plays lighter on battery. A 900-clip project that used to grow to 4.9 GB in a long session now ends near 1.8 GB.
- Export queue, quality tiers, platform limits built into the presets, 360° / 180° / VR export and a GPU encoder fallback chain that ends on the CPU. A failed or cancelled export cleans up after itself.
- Safe mode and Low-spec mode for older computers, and Find missing media to relink files from a folder.

## Layout

- Press and hold any button on the top bar, under the preview or on the timeline toolbar, then drag it where you want it. Pick a layout per timeline in Settings › Layout and resize the timeline.
- Guided Tutorial tours outline the real buttons as you learn.
- Updates install themselves on Windows from this repository's newest release.

The full list of what differs from Drift, with the files each change touches, is in [DAFIN.md](DAFIN.md). Work since the last release is tracked in [CHANGELOG.md](CHANGELOG.md).

<details>
<summary>More of the engine in action (screenshots from Drift's original interface; Dafin's look differs)</summary>

![Keyframes](docs/screenshots/keyframes.png)

![Masks and tracking](docs/screenshots/masking-tracking.png)

![3D models](docs/screenshots/3d-model.png)

![Subtitles](docs/screenshots/subtitles.png)

</details>

## Why Dafin exists

Dafin started as one person's plan to move to Linux without giving up a fast, friendly editing workflow, with a media library on the left, properties next to it, the preview on top and the timeline below. It has since grown well beyond that into its own editor. Windows is the main test platform today, and Linux is kept working alongside it.

## How it works

Dafin is a C++ application with a Qt 6 and QML interface. FFmpeg handles decoding and encoding. Drift's single compositor draws both the preview and the export, so what you see is what you get. Dafin's changes sit on top of that engine, mostly in the QML interface and the asset panels.

## Download

Windows installers and portable builds are produced by the Dafin release workflow and published on the [Releases page](https://github.com/laur23212/Dafin/releases). Linux builds (AppImage) come from the same workflow. Between releases, the newest builds are available from the Build workflow on the Actions page. Building locally is described in [docs/BUILDING.md](docs/BUILDING.md).

## How Dafin is made

Dafin is an open-source video editor forked from Drift by CutWire Studios and developed by Laurențiu Lucaci, using Claude and ChatGPT for code and asset generation.

AI tools made this fork possible, but Dafin is strictly human-directed. It is not "vibe-coded" and it is not AI slop, and it is not a weekend project. It is long-term, dedicated development driven by the author's experience as a YouTuber. The goal is to make Dafin the best editor it can be, and to keep improving it for a long time to come.

- The project owner sets the goals, tests every build on Windows and decides what ships.
- Claude writes the code. Work is split into daily batches: each chat takes one task on its own branch and hands over a bundle, and one chat combines the bundles and pushes once. [CLAUDE.md](CLAUDE.md) holds the rules that keep several chats from overwriting each other.
- ChatGPT is the project's artist and makes the custom assets and templates, such as the sound effects.
- GitHub Actions builds everything, so no local toolchain is needed. A Windows installer takes about an hour the first time, while Skia and Qt are built and cached.

## For developers

- [DAFIN.md](DAFIN.md): what is different from Drift, stock media sources, building and publishing
- [CLAUDE.md](CLAUDE.md): rules for working on the repository with several chats at once
- [Building, testing, packaging, and architecture](docs/BUILDING.md)
- [MCP and agent access](docs/MCP.md), [the AI assistant](docs/assistant.md) and [local AI](docs/local-ai.md)
- [GPU effects](docs/gpu-effects.md) and [GPU transitions](docs/gpu-transitions.md)

## Help and feedback

Found a bug or have an idea? Open an issue. The changelog lists what is already fixed or added on main since the last release.

## Credits

Dafin is based on Drift by CutWire Studios, and the About box keeps that credit. Stock media comes from Coverr, Pixabay, Wikimedia Commons, the Internet Archive, NASA, Openverse, Jamendo, Freesound, Iconify, GIPHY, DiceBear, Poly Pizza and Sketchfab under their own licenses.

## License

GPLv3, see [LICENSE](LICENSE). Copyright © CutWire Studios and Dafin contributors.

<sub>Photos in the pictures: valley by <a href="https://unsplash.com/photos/M6XC789HLe8">Aniket Doele</a>, dahlia by <a href="https://unsplash.com/photos/iGrsa9rL11o">Tj Holowaychuk</a>, beach by <a href="https://unsplash.com/photos/Ai2TRdvI6gM">Nattu Adnan</a>, canyon by <a href="https://unsplash.com/photos/WeYamle9fDM">Ashim D'Silva</a>, others from Unsplash and Pexels.</sub>
