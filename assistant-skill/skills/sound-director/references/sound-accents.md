# Sound accents: level, density and sources

**Provenance:** adapted for Dafin from the sound notes of Ghost Editor (kurbaitaev, MIT). The offsets and densities are that project's starting values, not Dafin-verified rules. The user's request and measured audio outrank this file.

Why it matters: a kit of short accents (pops, whooshes, impacts) set louder than the voice and then squashed by a limiter sounds cheap, and a deep thud below what a phone speaker reproduces is wasted. Level each accent against the voice, not against a number.

## Order

1. Fix and level the voice first (`analyze_loudness`, `set_volume`, `add_audio_effect`). Accents are set against the leveled voice.
2. Measure the voice peaks over the words that stay in the edit. Do not use the source file's peaks if the mix changed them; use the timeline mix waveform (`get_waveform`).
3. Place each accent relative to those peaks, by role. Starting offsets below the voice peak: UI pops and ticks about 14 dB, whooshes about 12 dB, impacts about 8 dB. A meme or reaction sound may sit near the voice, never above it.
4. Do not add gain after the mix to compensate. If the result is too quiet, lower the voice-relative offsets less, not the whole mix more.
5. Measure the result: `analyze_loudness` on the final mix, then `export_video` and measure the exported file separately. Signal levels show balance, not taste; do not claim a mix sounds good.

## Density

- Subtle accents (pops, whooshes on cards or text): roughly 6 to 12 a minute in an energetic short edit. Fewer for tutorials, documentaries and anything calm.
- Reaction or meme sounds: roughly 1 to 3 a minute, never the same one twice.
- A text slam can be a whoosh leading into an impact on the frame the text lands.
- Leave hard cuts dry in fast creator styles; a tap on every cut sounds mechanical.
- Use several variants of a sound so a row of similar elements does not repeat one sample.
- A reaction sound goes after the punchline word, in the pause. Shorten its tail (trim the clip and fade it out over about 0.3 s) so it is gone before the next word; if it does not fit, make the pause a little longer by choosing a later cut, not by squeezing the sound.

## Sources

- Dafin Sound Effects (Audio › Online): 335 original, royalty-free effects built into the app. Prefer them. Check which ops add them to the project with `search` before calling.
- Other online sources carry their own licences; read the licence shown on the card.
- Do not add sounds ripped from YouTube or other sites. They may be fine to post on one platform and flagged on another, and the licence is not yours to assume.

## Report

Say how many accents were added, at which offsets, the measured integrated loudness and true peak of the mix and of the export, and how to undo.
