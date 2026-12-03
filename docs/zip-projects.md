# Projects in ZIP archives

A Dafin project can live in an ordinary `.zip`: one portable file holding the timeline and every
file it uses, which any unzip tool opens and which Dafin opens without the user unpacking it.
Dafin also browses any other ZIP (a client's footage, a sticker pack): it shows what is inside,
previews it, and imports only the files picked. It can also add files to any ZIP without
unpacking it.

This builds on the `.drift` container (`engine/project/ProjectBundle.*`) rather than beside it:
the same manifest, the same media layout (`bundle::planLayout`, shared by both), the same
`readManifest` / `extract` / `write` contract, so `ProjectFileController` treats the two alike.

| Layer | Files | Qt |
|---|---|---|
| Archive engine: zip64, CRC-checked streaming reads, atomic rewrite, journaled append, recovery | `src/core/base/zip/ZipStore.*` | no (C++20 + zlib) |
| Projects and browsing on top of it | `src/engine/project/ZipProject.*` | QtCore |
| Editor: open, drop, save, browse, add files | `ProjectFileController.*`, `ZipBrowserDialog.qml`, `MediaImport.qml`, `Main.qml`, `EditorHeader.qml`, projects menu | yes |
| Tests | `tests/tst_zipstore.cpp` (no Qt), `tests/tst_zipproject.cpp` | |

## What the user gets

| Operation | Behaviour |
|---|---|
| Open ZIP | Open › a `.zip`. A Dafin project opens. Its media is unpacked once into `<AppData>/projects/<id>/media`, the same place a `.drift` uses, each file checked against its SHA-256 and CRC-32. Reopening reuses what is already there. |
| Drag and drop | A `.zip` dropped on Media, or the app launched with one, opens the project (after the unsaved-work prompt) or the ZIP browser. A ZIP is never imported as a media file. |
| Preview | ZIP browser: picking an image, video or sound unpacks that one file to the archive's cache folder (`<AppData>/zip-media/<name>-<hash>`) and plays it. |
| Import | Tick files › **Import to Media** or **Add to timeline**. Only the ticked files are unpacked. They are marked to travel inside the project, so a later `.drift` or `.zip` save embeds them and the project never depends on the cache folder. |
| Edit | As usual: the timeline uses ordinary files. |
| Add files | ZIP browser › **Add files…**: puts files into the archive itself without unpacking it. In a ZIP project, imported footage, audio, stickers and the rest go into the archive on the next save. |
| Save | Saving a ZIP project writes only what changed. Media already in the archive is kept: by default it is copied across as stored bytes into the new archive, or, with fast append, nothing of it is written at all. |
| Export | Unchanged: export reads the unpacked files. |
| Portability | **Save as ZIP…** (projects menu), or a `.zip` name in Save / Save with media: every source goes inside. |

## The format

```
dafin/project.json            deflated. The .drift manifest (format, project, addons, media,
                              document) plus "container": "zip"; each embedded media entry also has
                              "entry" (its ZIP entry), "size", "sha256" and "sourceModified".
dafin/backups/project-*.json  the five manifests before this one
media/<fileName>              each embedded file, stored (uncompressed), named like its .drift
                              extraction path (document resources keep their relative layout)
anything else                 the user's own entries, kept across saves
```

- Media is **stored**, not compressed. Video, audio and images are compressed already, and a
  stored entry is a plain byte range of the archive (`zipstore::storedRange`). A player can read it
  in place with no unpacking (see "Not done yet").
- **zip64** is written whenever any value needs it: entries or archives past 4 GiB, more than 65535
  entries. This was checked here with a real 4.1 GiB archive, read back by Python `zipfile` and
  Info-ZIP `unzip`.
- **Integrity:** every read checks the entry's CRC-32 and size. Unpacked media is also checked
  against its SHA-256 before it lands (`QSaveFile`, so a bad file never replaces a good one). A
  manifest naming an entry that is missing or the wrong size is refused.
- **Version gate:** the same as `.drift` (`kFormatMajor`), plus a `containerVersion` for the ZIP
  layout.
- **Safety:** entry names are checked (`zipstore::isSafeName`: no absolute paths, `..`, drive
  letters, backslashes or NUL) before anything is joined to a folder. The parser bounds-checks
  every offset; 4000 random corruptions of an archive are rejected without a crash (under ASan and
  UBSan).

## Saving

`zipproject::write` reads the archive already at the path, if any, and sorts its entries into
three kinds:

- **Ours:** the manifest, its backups, and the media the manifest names.
- **Kept media:** an entry whose file is unchanged, recognised in either of two ways:
  - the archive's own unpacked copy in `extractionDir`, at the same size, when the archive holds
    the same project id;
  - the source file it was copied from, with the same modification time as recorded in the
    manifest (a project saved into the archive in this session and never reopened from it).
- **The user's:** everything else, kept as it is. Save As over some other file
  (`replaceExisting`) keeps nothing.

Then it writes, in one of two ways.

### Rewrite (default)

Rewrite builds a complete new archive in a temporary file beside the target. Kept entries are
copied as their stored bytes, with their CRC checked on the way, and never decompressed or
recompressed. New media is streamed in and hashed as it is copied, and the manifest is generated
last so it can state those hashes. The file is flushed, then renamed over the target and the
folder is flushed. At every moment the target is the old archive or the new one. The cost is one
copy of the archive and that much free disk space. The hard-link backup in `backups/` is made just
before the rename (`WriteOptions::beforeRewrite`).

### Fast append (off by default)

Turn it on with the setting `Projects/zipFastAppend = true`, or `DAFIN_ZIP_FAST_APPEND=1` for one
run (`ProjectFileController::zipFastAppend`; there is no settings UI yet). Saving the archive a
project was opened from then writes only:

- the new media,
- a backup copy of the previous manifest,
- the new manifest,
- a new central directory that drops entries no longer used.

With 20 GB of footage in the archive and a 5 MB sticker pack added, about 5 MB plus the manifest
is written.

Dropped and replaced entries stay in the file as dead bytes until a rewrite reclaims them.
`Directory::deadBytes()` counts them, and a save rewrites instead of appending once they pass
256 MB or a quarter of the file.

### Why an interrupted append is always recoverable

1. **Nothing below the old end of the file is ever written.** The appender's writer refuses any
   write below the old length (`ArchiveWriter::m_floor`). New entries, then the new central
   directory and end records, go after the old end record. The old archive is therefore always
   intact as a prefix of the file.
2. **The journal comes first.** Before the archive is touched, `<archive>.dafin-journal` is
   written: the old length, plus a CRC-32 of the last 64 KiB before it, with a checksum of its
   own. The journal is flushed, and its folder is flushed.
3. **Commit.** The archive is flushed, then the journal is removed and the folder flushed. The
   removal is the commit.
4. **Recovery.** Every reader runs `recoverInterruptedAppend` first. If a journal is present and
   intact, the archive is truncated to the old length, giving back the old archive byte for byte,
   and the journal is removed. If the journal is torn, it never got as far as step 3's
   precondition, so the archive was never touched and only the journal is removed. If the archive
   no longer matches the journal (shorter, or a different tail, meaning something else replaced
   it), nothing is changed, the journal is kept, and the user is told.
5. **Hard links.** The backups folder is filled by hard links, and appending to a linked file would
   change the backup too. An archive with more than one link is never appended to (`NeedsRewrite`).
   The save then falls back to a rewrite, which replaces the link instead.

Until Dafin reopens an archive whose append was cut off, another unzip tool may call it damaged:
its last end record is not at the end of the file. Dafin restores it on open.

**The proof:** `tst_zipstore`'s `crashMatrixAppend` runs the append against an in-memory file
system that can die at each single write, flush, create, rename or remove. After each death it
"loses power" in every way the OS allows, for each file with unflushed changes independently:

- all data kept,
- nothing since the last flush,
- size kept but data zeroed,
- the first half of the writes,
- every other write, out of order.

Unflushed directory changes are also undone. Each outcome is recovered and must be exactly the old
archive or exactly the new one, with every entry's checksum verified, no journal left, and a
further append still working. The matrix runs with and without zip64 records. `crashMatrixRewrite`
does the same for the atomic rewrite. Results here: 16 crash points and 68 outcomes per append
matrix, 15 points and 30 outcomes for the rewrite, all passing. `tst_zipproject` covers the
project layer, including an interrupted append rolled back on open.

**Why it is still off by default:** the matrix models POSIX semantics. Windows (`FlushFileBuffers`,
`MoveFileExW`, no directory flush, other programs holding the file open) is covered by CI's test
run only, and nobody has used it on real projects yet. Turn it on by default once the Windows test
run has passed and it has been used for a while.

## Not done yet

- **Reading media in place.** Opening a ZIP project unpacks its media once (like a `.drift`), so a
  20 GB project needs 20 GB of cache the first time it is opened. Stored entries are byte ranges
  ready for it (`storedRange`). The next step is an AVIO context in `openMediaInput`, so FFmpeg
  reads them in place and only stills, fonts and Lottie resources are unpacked.
- **A settings switch** for fast append (the property exists).
- **Clearing the ZIP browser's cache folder** (`zip-media/`) of archives that are gone.
- **Encrypted entries** and compression methods other than stored and deflate are listed but
  refused.
