#!/usr/bin/env python3
"""Build the Free Music Archive index Dafin searches (Audio > Music > Free Music Archive).

FMA's live API was retired, but its catalogue is published as the FMA dataset
(https://github.com/mdeff/fma, metadata CC BY 4.0). This script turns that dataset's metadata into
one small file: a tab-separated list of tracks, compressed the way Qt's qUncompress() reads it.

    python3 tools/fma/build_fma_index.py fma_metadata.zip  -o fma-index.tsv.qz
    python3 tools/fma/build_fma_index.py fma_metadata/     -o fma-index.tsv.qz

fma_metadata.zip: https://os.unil.cloud.switch.ch/fma/fma_metadata.zip (342 MB; also mirrored on
Academic Torrents). Only raw_tracks.csv, genres.csv and echonest.csv are read.

Publish the result as the asset "fma-index.tsv.qz" of the GitHub release "fma-index"
(.github/workflows/fma-index.yml does all of this), or point Dafin at another copy with the
setting AssetProviders/fmaIndex. A copy at <app data>/fma/fma-index.tsv.qz is used as it is.

Kept: tracks whose licence lets a video use them (CC BY, BY-SA, BY-NC, BY-NC-SA, CC0, public
domain, Free Art License). Dropped: No-Derivatives licences (setting music to video is a
derivative), "all rights reserved" and anything unknown.

Columns (FreeMusicArchiveProvider::parseIndex):
    id  title  artist  album  genres  seconds  licence  commercial  moods  path  listens
genres / moods are comma lists of the ids in AssetProvider.cpp searchFilters(); path is the
track page under https://freemusicarchive.org/music/.
"""

import argparse
import csv
import io
import os
import re
import struct
import sys
import zipfile
import zlib

csv.field_size_limit(sys.maxsize)

# FMA genre titles (any level) -> Dafin genre ids. Checked against the title in lower case,
# first match wins; the track's top-level genre is checked too.
GENRE_RULES = [
    ("soundtrack", ("soundtrack", "cinematic", "film", "score")),
    ("ambient", ("ambient", "drone", "new age")),
    ("metal", ("metal",)),
    ("reggae", ("reggae", "dub", "ska")),
    ("lounge", ("easy listening", "lounge", "chill", "downtempo", "trip-hop")),
    ("soul", ("soul", "r&b", "rnb", "funk", "disco")),
    ("hiphop", ("hip-hop", "hip hop", "rap", "beats")),
    ("electronic", ("electronic", "techno", "house", "dance", "idm", "glitch", "chiptune", "dubstep",
                    "drum & bass", "breakcore", "electro")),
    ("experimental", ("experimental", "noise", "avant", "sound art", "musique")),
    ("classical", ("classical", "chamber", "opera", "symphony", "baroque", "contemporary classical")),
    ("jazz", ("jazz", "swing", "bebop")),
    ("blues", ("blues",)),
    ("country", ("country", "bluegrass")),
    ("folk", ("folk", "singer-songwriter", "old-time", "americana")),
    ("world", ("international", "world", "latin", "african", "afrobeat", "balkan", "brazilian",
               "celtic", "indian", "middle east", "asia", "flamenco", "klezmer", "polka")),
    ("pop", ("pop",)),
    ("rock", ("rock", "punk", "garage", "grunge", "shoegaze", "post-rock", "indie")),
    ("instrumental", ("instrumental",)),
]
GENRE_IDS = [g for g, _ in GENRE_RULES]


def genre_ids(titles, instrumental):
    found = []
    for title in titles:
        t = title.lower()
        for gid, needles in GENRE_RULES:
            if gid not in found and any(n in t for n in needles):
                found.append(gid)
    if instrumental and "instrumental" not in found:
        found.append("instrumental")
    return found


def moods_for(f, genres):
    """Echo Nest audio features (0..1) -> Dafin mood ids. Only ~13,000 tracks have them."""
    v, e = f.get("valence"), f.get("energy")
    if v is None or e is None:
        return []
    a = f.get("acousticness", 0.5)
    i = f.get("instrumentalness", 0.0)
    out = []
    if v >= 0.6 and e >= 0.4:
        out.append("happy")
    if e >= 0.75:
        out.append("energetic")
    if e <= 0.3:
        out.append("calm")
    if v <= 0.3 and e <= 0.5:
        out.append("sad")
    if v <= 0.2 and e >= 0.5:
        out.append("dark")
    if e >= 0.65 and (set(genres) & {"soundtrack", "classical", "instrumental"} or i >= 0.7):
        out.append("epic")
    if 0.4 <= v <= 0.75 and e <= 0.5 and a >= 0.5:
        out.append("romantic")
    if e <= 0.4 and i >= 0.6 and 0.25 <= v <= 0.7:
        out.append("dreamy")
    return out


def licence(url, title):
    """(display name, commercial OK) or None when the licence does not allow use in a video."""
    u = (url or "").lower()
    t = (title or "").lower()
    if "publicdomain/zero" in u or "cc0" in t:
        return ("CC0 1.0", True)
    if "publicdomain" in u or "public domain" in t:
        return ("Public domain", True)
    if "artlibre" in u or "free art" in t:
        return ("Free Art License", True)
    m = re.search(r"creativecommons\.org/licenses/([a-z-]+)/([0-9.]+)", u)
    if not m:
        return None
    code, version = m.group(1), m.group(2)
    if "nd" in code.split("-"):
        return None
    return ("CC %s %s" % (code.upper(), version), "nc" not in code.split("-"))


def seconds(text):
    parts = [p for p in (text or "").strip().split(":") if p]
    try:
        total = 0
        for p in parts:
            total = total * 60 + int(float(p))
        return total
    except ValueError:
        return 0


def clean(text):
    return re.sub(r"\s+", " ", (text or "").replace("\t", " ")).strip()


class Source:
    """The dataset files, from the zip or an unpacked folder."""

    def __init__(self, path):
        self.zip = zipfile.ZipFile(path) if path.endswith(".zip") else None
        self.dir = None if self.zip else path

    def open(self, name):
        if self.zip:
            for member in self.zip.namelist():
                if member.endswith("/" + name) or member == name:
                    return io.TextIOWrapper(self.zip.open(member), encoding="utf-8", newline="")
            raise FileNotFoundError(name)
        for root, _, files in os.walk(self.dir):
            if name in files:
                return open(os.path.join(root, name), encoding="utf-8", newline="")
        raise FileNotFoundError(name)


def read_genres(src):
    titles, parents = {}, {}
    with src.open("genres.csv") as f:
        for row in csv.DictReader(f):
            gid = row.get("genre_id", "").strip()
            titles[gid] = row.get("title", "").strip()
            parents[gid] = row.get("top_level", "").strip()
    return titles, parents


def read_echonest(src):
    """track_id -> {feature: value}. echonest.csv has several header rows; the feature names sit
    in the last one before the data."""
    wanted = ("acousticness", "energy", "instrumentalness", "valence")
    out = {}
    try:
        f = src.open("echonest.csv")
    except FileNotFoundError:
        return out
    with f:
        cols = {}
        for row in csv.reader(f):
            if not row:
                continue
            if not row[0].strip().isdigit():
                for i, cell in enumerate(row):
                    if cell.strip() in wanted and cell.strip() not in cols:
                        cols[cell.strip()] = i
                continue
            feats = {}
            for name, i in cols.items():
                try:
                    feats[name] = float(row[i])
                except (ValueError, IndexError):
                    pass
            out[row[0].strip()] = feats
    return out


def build(src):
    gtitles, gtop = read_genres(src)
    echonest = read_echonest(src)
    rows, kept, dropped = [], 0, 0
    with src.open("raw_tracks.csv") as f:
        for r in csv.DictReader(f):
            tid = r.get("track_id", "").strip()
            url = r.get("track_url", "").strip()
            lic = licence(r.get("license_url"), r.get("license_title"))
            m = re.search(r"freemusicarchive\.org/music/(.+)$", url)
            if not tid or not m or not lic:
                dropped += 1
                continue
            path = m.group(1).strip("/") + "/"
            ids = re.findall(r"'genre_id':\s*'(\d+)'", r.get("track_genres", "") or "")
            titles = [gtitles.get(g, "") for g in ids] + [gtitles.get(gtop.get(g, ""), "") for g in ids]
            titles += re.findall(r"'genre_title':\s*'([^']*)'", r.get("track_genres", "") or "")
            genres = genre_ids([t for t in titles if t], (r.get("track_instrumental") or "0").strip() == "1")
            moods = moods_for(echonest.get(tid, {}), genres)
            title = clean(r.get("track_title")) or "Untitled"
            rows.append((
                tid, title, clean(r.get("artist_name")), clean(r.get("album_title")),
                ",".join(genres), str(seconds(r.get("track_duration"))), lic[0], "1" if lic[1] else "0",
                ",".join(moods), path, str(int(float(r.get("track_listens") or 0))),
            ))
            kept += 1
    rows.sort(key=lambda row: -int(row[10]))
    header = "#fma-index v1\tid\ttitle\tartist\talbum\tgenres\tseconds\tlicence\tcommercial\tmoods\tpath\tlistens\n"
    body = "".join("\t".join(row) + "\n" for row in rows)
    return (header + body).encode("utf-8"), kept, dropped


def qcompress(data):
    """What Qt's qCompress() writes: the length (4 bytes, big endian), then a zlib stream."""
    return struct.pack(">I", len(data)) + zlib.compress(data, 9)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("metadata", help="fma_metadata.zip or its unpacked folder")
    ap.add_argument("-o", "--output", default="fma-index.tsv.qz", help=".qz (compressed) or .tsv (plain)")
    args = ap.parse_args()
    data, kept, dropped = build(Source(args.metadata))
    out = qcompress(data) if args.output.endswith(".qz") else data
    with open(args.output, "wb") as f:
        f.write(out)
    print("%s: %d tracks kept, %d left out (licence or no page), %.1f MB" %
          (args.output, kept, dropped, len(out) / 1e6))


if __name__ == "__main__":
    main()
