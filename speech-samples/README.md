# Speech samples

Short clips that let people hear a voice engine before downloading it (Extras and the Speech tab's
*Add-ons for speech*). Every clip is AI-generated and is labelled so where it plays. That is
required by Supertonic's licence (OpenRAIL-M, use restriction 5) and is the honest thing to do for
the others.

`samples.json` lists the clips per engine. A clip that is listed but missing is not shown, so the
list can be ahead of the files. Every voice reads one Romanian sentence (`text.ro`, with ă, â, î, ș
and ț; Supertonic has no letter ă, so its clips also show that limit) and one English sentence
(`text.en`).

| Folder | Made by | How |
|---|---|---|
| `supertonic/` | `tools/speech-samples/make_supertonic_samples.py` | Dafin's own Supertonic code on the pinned model, CPU, about a minute |
| `moss/` | `tools/speech-samples/make_moss_samples.py` | openmoss on a graphics card, copying `reference.ogg` |

Clips are Ogg Opus, mono, 32 kb/s, about 25 KB each (about 550 KB for all of them). The MOSS reference recording must be a voice
whose owner agreed to have it copied and shared with Dafin (see `docs/voice-packs.md`, Rights).

Dafin looks for this folder next to the program (`speech-samples/`), in `../Resources/` on macOS,
in `$DAFIN_SPEECH_SAMPLES_DIR`, and in the source tree in development builds.
