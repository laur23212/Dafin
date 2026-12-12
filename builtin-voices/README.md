# Built-in voices

One folder per voice. Each shows up in the Speech tab next to "Default".

    builtin-voices/<folder>/voice.json       {"name": "Ana - story"}
    builtin-voices/<folder>/reference.wav    or reference.flac

The recording is what the voice is copied from: 5 to 20 seconds of one person, no music or noise.
The copy tends to follow its mood, so record a story voice reading a story.

Ship only recordings that are public domain or CC0, or whose speaker agreed in writing to have
their voice copied and distributed with Dafin. Note the source and licence in `voice.json`
(`"source"`, `"licence"`). No voices taken from commercial services, films, videos or celebrities.

To try a folder without rebuilding, point `DAFIN_VOICES_DIR` at the directory that holds it.
