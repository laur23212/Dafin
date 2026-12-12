#!/usr/bin/env python3
"""Dafin: makes speech-samples/moss/*.ogg on a computer with a graphics card, using the same
openmoss program and model Dafin installs from Extras.

    python tools/speech-samples/make_moss_samples.py --cli PATH/TO/moss-tts-cli[.exe]
        --model PATH/TO/moss-tts-local-1.5-q8_0.gguf --reference voice.wav [--aux-cpu]

--reference: 5 to 20 seconds of one person whose owner agreed to have the voice copied and shared
with Dafin (docs/voice-packs.md, Rights). It is saved beside the clip so Extras can play both.
--aux-cpu: keep the audio part on the processor, as Dafin does on cards under 12 GB (an 8 GB
RTX 3070 needs it).

moss-tts-cli is in Dafin's add-on folder after installing "MOSS speech engine" in Extras
(Windows: %APPDATA%/Dafin/Dafin/addons/dafin.moss-tts-server.vulkan/...), or in an openmoss
release (github.com/pwilkin/openmoss/releases). Needs ffmpeg with libopus on PATH.
"""
import argparse
import json
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
SAMPLES = ROOT / "speech-samples"


def to_opus(src, ogg, seconds=None):
    ogg.parent.mkdir(parents=True, exist_ok=True)
    cmd = ["ffmpeg", "-v", "error", "-y", "-i", str(src)]
    if seconds:
        cmd += ["-t", str(seconds)]
    cmd += ["-ac", "1", "-c:a", "libopus", "-b:a", "32k", "-application", "voip", str(ogg)]
    subprocess.run(cmd, check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    ap.add_argument("--model", required=True)
    ap.add_argument("--reference", required=True)
    ap.add_argument("--aux-cpu", action="store_true")
    args = ap.parse_args()

    listing = json.loads((SAMPLES / "samples.json").read_text(encoding="utf-8"))
    names = {"ro": "Romanian", "en": "English"}
    work = pathlib.Path(tempfile.mkdtemp(prefix="moss-samples-"))
    for entry in listing["moss"]:
        wav = work / f'{entry["voice"]}.wav'
        cmd = [args.cli, "--model", args.model, "--text", listing["text"][entry["lang"]],
               "--language", names[entry["lang"]], "--reference", args.reference,
               "--seed", "1", "--output", str(wav)]
        if args.aux_cpu:
            cmd.append("--aux-cpu")
        subprocess.run(cmd, check=True)
        to_opus(wav, SAMPLES / entry["file"])
        if entry.get("reference"):
            to_opus(args.reference, SAMPLES / entry["reference"], seconds=12)
        print(entry["file"])


if __name__ == "__main__":
    main()
