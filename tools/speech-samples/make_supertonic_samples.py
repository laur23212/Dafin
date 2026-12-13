#!/usr/bin/env python3
"""Dafin: makes speech-samples/supertonic/*.ogg, one clip per preset voice, with Dafin's own
Supertonic code (supertonic_say.cpp + SupertonicCore.cpp), so the samples are what the app makes.

    python3 -I tools/speech-samples/make_supertonic_samples.py [--model DIR] [--unknown drop|lastrow|zero]

Needs: network access to huggingface.co (the first run downloads the pinned model, about 400 MB,
into ~/.cache/dafin-supertonic-3 and checks every file), g++, ffmpeg with libopus, and Python's
onnxruntime package (its library is linked; nothing else from it is used).

--unknown: how a character without an id is passed on. Dafin uses "drop"; the others are
Supertone's Python/C++ examples ("lastrow") and its web demo ("zero"). With --compare, all three
are made for F1 into /tmp/supertonic-compare. The pinned model has ids for every mark of the
Romanian sentence (the breve of ă included), so the three come out identical for it.
"""
import argparse
import hashlib
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unicodedata
import urllib.request

REPO = "supertone-oss-archive/supertonic-3"
REV = "aafc6e32416a594460b32413efc49d7fe4ce6d46"
# The same pins as DirectAddons.cpp (supertonicAddon): sha256 for LFS files, git blob ids otherwise.
FILES = {
    "onnx/duration_predictor.onnx": (3700147, "sha256", "c3eb91414d5ff8a7a239b7fe9e34e7e2bf8a8140d8375ffb14718b1c639325db"),
    "onnx/text_encoder.onnx": (36416150, "sha256", "c7befd5ea8c3119769e8a6c1486c4edc6a3bc8365c67621c881bbb774b9902ff"),
    "onnx/vector_estimator.onnx": (256534781, "sha256", "883ac868ea0275ef0e991524dc64f16b3c0376efd7c320af6b53f5b780d7c61c"),
    "onnx/vocoder.onnx": (101424195, "sha256", "085de76dd8e8d5836d6ca66826601f615939218f90e519f70ee8a36ed2a4c4ba"),
    "onnx/tts.json": (8253, "blob", "28575b0793c92607a0f0a292550df9bd17709a79"),
    "onnx/unicode_indexer.json": (277676, "blob", "3aaf4d33024aff0be455633c24b3636b3a810150"),
    "LICENSE": (15007, "blob", "1e2cbe6cef94c8cdf3ed1fcebc0f5317ca7ad5a1"),
    "voice_styles/F1.json": (292046, "blob", "421365f307ed1535d8da16845031d0e9fa3e60c5"),
    "voice_styles/F2.json": (292423, "blob", "b09a3a433df8a4856d1d7d64736a56ddf37a4ea3"),
    "voice_styles/F3.json": (290794, "blob", "a366f94c77c4b440404071f1a52bed3ccf83a5ff"),
    "voice_styles/F4.json": (291808, "blob", "39c78a52795320c6101b7eaf984c0e2352fbdc18"),
    "voice_styles/F5.json": (291479, "blob", "06983f8816ad00a8eeb7efd37a33d457587e16f8"),
    "voice_styles/M1.json": (291748, "blob", "bddfff85a7c4c140c11620bd7005d86681dccdac"),
    "voice_styles/M2.json": (292055, "blob", "602ff6c4d6d48cdb71c37461f7c175d71fe8b34b"),
    "voice_styles/M3.json": (290198, "blob", "000b60436b77619b933fdc33628ad737595e6794"),
    "voice_styles/M4.json": (291522, "blob", "aae253ae81185fa06a6469c3f1cdff04ed121ddf"),
    "voice_styles/M5.json": (291469, "blob", "0536b252698830f8536c077edcb94e1ce4768ab6"),
}

ROOT = pathlib.Path(__file__).resolve().parents[2]
SAMPLES = ROOT / "speech-samples"


def check(path, size, kind, digest):
    data = path.read_bytes()
    if len(data) != size:
        return False
    if kind == "sha256":
        return hashlib.sha256(data).hexdigest() == digest
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest() == digest


def fetch_model(target):
    for rel, (size, kind, digest) in FILES.items():
        path = target / rel
        if path.exists() and check(path, size, kind, digest):
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        url = f"https://huggingface.co/{REPO}/resolve/{REV}/{rel}"
        print("download", rel, flush=True)
        with urllib.request.urlopen(url) as r, open(path, "wb") as f:
            shutil.copyfileobj(r, f)
        if not check(path, size, kind, digest):
            sys.exit(f"{rel}: size or hash does not match the pinned one")


def build(out):
    import onnxruntime  # only for the path of its shared library

    capi = pathlib.Path(onnxruntime.__file__).parent / "capi"
    lib = next(capi.glob("libonnxruntime.so*"))
    libdir = pathlib.Path(tempfile.mkdtemp(prefix="ortlib-"))
    (libdir / "libonnxruntime.so.1").symlink_to(lib)
    cmd = ["g++", "-std=c++17", "-O2", f"-I{ROOT/'src'}", f"-I{ROOT/'third_party/onnxruntime/include'}",
           str(ROOT / "tools/speech-samples/supertonic_say.cpp"),
           str(ROOT / "src/engine/ml/speech/tts/SupertonicCore.cpp"),
           "-o", str(out), f"-L{libdir}", "-l:libonnxruntime.so.1", f"-Wl,-rpath,{libdir}"]
    subprocess.run(cmd, check=True)


def normalize_for_model(text, indexer):
    """SupertonicTts::normalizeForModel, in Python: fold Romanian s/t to the form the model knows,
    plain quotes for the Romanian ones, then NFKD."""
    known = lambda cp: cp < len(indexer) and indexer[cp] >= 0
    comma = known(0x0326) or not known(0x0327)
    pairs = [("Ş", "Ș"), ("ş", "ș"), ("Ţ", "Ț"), ("ţ", "ț")]
    for cedilla, comma_below in pairs:
        text = text.replace(cedilla, comma_below) if comma else text.replace(comma_below, cedilla)
    text = text.replace("„", '"').replace("‟", '"')
    return unicodedata.normalize("NFKD", text)


def say(tool, model, indexer_file, config, voice, lang, text, wav, unknown, work):
    style = json.loads((model / "voice_styles" / f"{voice}.json").read_text())

    def flat(x):
        return [v for a in x for b in a for v in b]

    style_file = work / f"{voice}.style"
    style_file.write_text("\n".join([
        " ".join(map(str, style["style_ttl"]["dims"])), " ".join(map(repr, flat(style["style_ttl"]["data"]))),
        " ".join(map(str, style["style_dp"]["dims"])), " ".join(map(repr, flat(style["style_dp"]["data"]))),
    ]) + "\n")
    text_file = work / "line.txt"
    text_file.write_text(text, encoding="utf-8")
    out = subprocess.run([str(tool), "--onnx", str(model / "onnx"), "--indexer", str(indexer_file),
                          "--style", str(style_file), "--config", config, "--lang", lang,
                          "--text", str(text_file), "--out", str(wav), "--seed", "1", "--unknown", unknown],
                         check=True, capture_output=True, text=True).stdout
    return out


def to_opus(wav, ogg):
    ogg.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(wav), "-ac", "1", "-c:a", "libopus",
                    "-b:a", "32k", "-application", "voip", str(ogg)], check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", default=os.path.expanduser("~/.cache/dafin-supertonic-3"))
    ap.add_argument("--unknown", default="drop", choices=["drop", "lastrow", "zero"])
    ap.add_argument("--compare", action="store_true")
    args = ap.parse_args()

    model = pathlib.Path(args.model)
    fetch_model(model)
    work = pathlib.Path(tempfile.mkdtemp(prefix="supertonic-samples-"))
    tool = work / "supertonic_say"
    build(tool)

    indexer = json.loads((model / "onnx/unicode_indexer.json").read_text())
    indexer_file = work / "indexer.txt"
    indexer_file.write_text(" ".join(map(str, indexer)))
    cfg = json.loads((model / "onnx/tts.json").read_text())
    config = f'{cfg["ae"]["sample_rate"]} {cfg["ae"]["base_chunk_size"]} {cfg["ttl"]["chunk_compress_factor"]} {cfg["ttl"]["latent_dim"]}'

    listing = json.loads((SAMPLES / "samples.json").read_text(encoding="utf-8"))
    if args.compare:
        dest = pathlib.Path("/tmp/supertonic-compare")
        dest.mkdir(exist_ok=True)
        text = normalize_for_model(listing["text"]["ro"], indexer)
        for policy in ("drop", "lastrow", "zero"):
            wav = dest / f"F1-ro-{policy}.wav"
            print(policy, say(tool, model, indexer_file, config, "F1", "ro", text, wav, policy, work).split())
        print("compare by ear in", dest)
        return

    for entry in listing["supertonic"]:
        text = normalize_for_model(listing["text"][entry["lang"]], indexer)
        wav = work / f'{entry["voice"]}.wav'
        report = say(tool, model, indexer_file, config, entry["voice"], entry["lang"], text, wav, args.unknown, work)
        to_opus(wav, SAMPLES / entry["file"])
        print(entry["file"], " ".join(report.split()))


if __name__ == "__main__":
    main()
