# Voice packs for the Speech tab

Voices beyond "Default" come as an Extras download (`tts.voices.dafin`, kind `tts-voices`), so
nothing is installed for people who never use speech. Dafin finds them in the add-on folder and also
in `<app data>/voices/` and `$DAFIN_VOICES_DIR` (for trying a pack without publishing it).

## Layout

The zip holds one folder per voice, at its top level:

    ana/voice.json            {"name": "Ana", "source": "...", "licence": "..."}
    ana/reference.wav         the voice's plain recording (or reference.flac)
    ana/tones/story.wav       optional: the same person reading as a storyteller
    ana/tones/furious.wav     optional: the same person, really angry

Tone and style file names are the ids in `src/engine/ml/speech/tts/SpeechScript.h`
(`speechTones()`): news, theatre, casual, story, cheerful, excited, calm, wistful, sad, irritated,
furious, disgusted, nervous, scared, surprised, sarcastic. A colour in the Speech tab's colouring
bar is only usable for a voice that has that sample.

Each recording: 5 to 20 seconds of one person, no music, no noise, read the way its name says.
The copied voice follows the mood of its recording, so the sample is what makes the tone.

The same recordings serve both engines that copy voices: Chatterbox and MOSS-TTS v1.5 (which
copies from the recording itself, at 48 kHz). Supertonic 3 has its own preset voices and does not
use packs. A voice for Romanian works best when it was recorded in Romanian.

## Rights

Ship only recordings whose speaker agreed in writing to have their voice copied and distributed
with Dafin, or that are public domain / CC0. Put the source and licence in `voice.json`. Nothing
from commercial services, films, videos or famous people.

## Publishing

1. Zip the folders (not a parent folder) as `dafin-voices-1.zip`.
2. Attach it to a GitHub release of `laur23212/dafin` tagged `voices-v1`. Dafin checks the
   download against the SHA-256 GitHub lists for the asset.
3. In `src/app/online/addons/DirectAddons.cpp` set `kVoicePackPublished = true`, and set
   `license` to the recordings' real licence (it is CC-BY-4.0 as a placeholder).
