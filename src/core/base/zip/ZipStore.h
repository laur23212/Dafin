#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Dafin: ZIP archives as project containers — read in place, rewritten safely, or appended to.
//
// Plain C++ and zlib, no Qt, so the storage rules (and the crash proofs in tests/tst_zipstore.cpp)
// are checked by a test that runs anywhere. drift::zip (ZipArchive.h) stays the small reader for
// .mogrt / .lottie / addon archives; this is the one for archives that can hold gigabytes.
//
// What it handles: stored and deflated entries, zip64 (entries and archives past 4 GiB, more than
// 65535 entries), UTF-8 names, data descriptors on read. What it refuses: encrypted entries,
// multi-disk archives, other compression methods (listed, but not read).
//
// Three ways to change an archive:
//   writeArchiveAtomically  builds a complete new archive in a temporary file next to the target
//                           and renames it over the target. The target is the old archive or the
//                           new one at every instant. Entries carried over from an existing
//                           archive are copied as their stored bytes (never decompressed and
//                           recompressed), with their CRC checked on the way.
//   appendEntries           adds entries (and drops or replaces others) without touching a single
//                           byte that is already in the file: new entries, then a new central
//                           directory, go after the old end. A journal written and flushed first
//                           lets recoverInterruptedAppend put the file back to its exact old bytes
//                           if the append is cut short. See docs/zip-projects.md for the proof.
//   recoverInterruptedAppend  run before reading an archive that may have been appended to.

namespace drift::zipstore {

using Path = std::filesystem::path;
// Return false to cancel. `total` may be 0 when unknown.
using ProgressFn = std::function<bool(std::uint64_t done, std::uint64_t total)>;

inline constexpr std::uint16_t kMethodStored = 0;
inline constexpr std::uint16_t kMethodDeflate = 8;

struct Entry
{
    std::string name; // UTF-8, '/'-separated, exactly as the central directory has it
    std::uint16_t method = kMethodStored;
    std::uint16_t flags = 0;
    std::uint32_t crc32 = 0;
    std::uint64_t compressedSize = 0;
    std::uint64_t size = 0;
    std::uint64_t localHeaderOffset = 0;
    std::uint16_t dosTime = 0;
    std::uint16_t dosDate = 0;
    std::uint16_t versionMadeBy = 0;
    std::uint32_t externalAttributes = 0;

    bool isDirectory() const { return !name.empty() && name.back() == '/'; }
    bool isEncrypted() const { return (flags & 0x0001) != 0; }
    bool isReadable() const
    {
        return !isEncrypted() && (method == kMethodStored || method == kMethodDeflate);
    }
};

struct Directory
{
    std::vector<Entry> entries;
    std::uint64_t centralDirOffset = 0;
    std::uint64_t centralDirSize = 0;
    std::uint64_t fileSize = 0;
    bool zip64 = false;

    // The last entry of that name (a well-formed archive has one).
    const Entry *find(std::string_view name) const;
    // Bytes the listed entries use (headers + data, not counting local extra fields) plus the
    // directory itself; the rest of the
    // file is space earlier appends left behind, which a rewrite reclaims.
    std::uint64_t liveBytes() const;
    std::uint64_t deadBytes() const { return fileSize > liveBytes() ? fileSize - liveBytes() : 0; }
};

// Names an extractor may join to a folder: relative, no "..", no drive, no backslash, no NUL.
bool isSafeName(std::string_view name);

// ── File access ─────────────────────────────────────────────────────────────────────────────
// Everything goes through this, so the tests can swap in a file system that "loses power" after
// any write and keeps only what was flushed.

class FileHandle
{
public:
    virtual ~FileHandle() = default;
    virtual bool readAt(std::uint64_t offset, void *data, std::size_t size) = 0; // all or nothing
    virtual bool writeAt(std::uint64_t offset, const void *data, std::size_t size) = 0;
    virtual bool sync() = 0;
    virtual bool truncate(std::uint64_t size) = 0;
    virtual std::optional<std::uint64_t> size() = 0;
    // Hard links to this file (1 for an ordinary file). Unknown → 1.
    virtual int linkCount() = 0;
};

enum class OpenMode {
    Read,          // existing file, read only
    ReadWrite,     // existing file
    CreateNew,     // fails if the file exists
    CreateReplace, // truncates
};

class FileSystem
{
public:
    virtual ~FileSystem() = default;
    virtual std::unique_ptr<FileHandle> open(const Path &path, OpenMode mode, std::string *error) = 0;
    virtual bool exists(const Path &path) = 0;
    virtual bool remove(const Path &path) = 0;
    // Replaces `to` in one step.
    virtual bool rename(const Path &from, const Path &to) = 0;
    // Makes a create / rename / remove inside `dir` durable (POSIX); a no-op where the platform
    // journals that itself (Windows).
    virtual bool syncDirectory(const Path &dir) = 0;
};

FileSystem &realFileSystem();

// ── Reading ─────────────────────────────────────────────────────────────────────────────────

std::optional<Directory> readDirectory(FileHandle &file, std::string *error);
std::optional<Directory> readDirectory(const Path &archive, std::string *error,
                                       FileSystem &fs = realFileSystem());

// Where an entry's stored bytes start (past its local header). Checks the local header.
std::optional<std::uint64_t> dataOffset(FileHandle &file, const Directory &dir, const Entry &entry,
                                        std::string *error);

// A stored entry is its own bytes at a fixed place in the archive: a player can read it there
// without extracting anything. nullopt for compressed or unreadable entries.
struct ByteRange
{
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
};
std::optional<ByteRange> storedRange(FileHandle &file, const Directory &dir, const Entry &entry,
                                     std::string *error);

// Streams the entry's uncompressed bytes to `sink` (false from sink = cancel), then checks size
// and CRC-32. A mismatch is an error: the caller must discard what it received.
using SinkFn = std::function<bool(const char *data, std::size_t size)>;
bool readEntry(FileHandle &file, const Directory &dir, const Entry &entry, const SinkFn &sink,
               std::string *error);
// Whole entry into memory, refused past `maxSize`.
std::optional<std::string> readEntryToMemory(FileHandle &file, const Directory &dir,
                                             const Entry &entry, std::uint64_t maxSize,
                                             std::string *error);
// Reads every entry through and checks its CRC (the whole archive's integrity).
bool verifyAll(FileHandle &file, const Directory &dir, const ProgressFn &progress, std::string *error);

// ── Writing ─────────────────────────────────────────────────────────────────────────────────

struct NewEntry
{
    enum class Source { Bytes, File, Existing, Generated };

    std::string name;
    Source source = Source::Bytes;
    std::string bytes;       // Source::Bytes
    Path file;               // Source::File: streamed in, stored (media is compressed already)
    Entry existing;          // Source::Existing: copied raw from the `from` archive
    // Source::Generated: called when the writer reaches this entry, so it can describe what was
    // written before it (a manifest listing the checksums of the media ahead of it). Empty
    // optional = fail the write.
    std::function<std::optional<std::string>()> generate;
    bool deflate = false;    // Source::Bytes and Source::Generated
    // Source::File: sees every chunk as it is copied (a SHA-256 alongside the CRC, say).
    std::function<void(const char *data, std::size_t size)> observe;
    std::uint16_t dosTime = 0, dosDate = 0; // 0/0 = now

    static NewEntry fromBytes(std::string name, std::string bytes, bool deflate);
    static NewEntry fromFile(std::string name, Path file);
    static NewEntry fromExisting(const Entry &entry, std::string newName = {});
    static NewEntry generated(std::string name, std::function<std::optional<std::string>()> generate,
                              bool deflate);
};

// A complete archive of `entries` at `target`, written to a temporary file beside it, flushed, and
// renamed over it. `from` is the archive Source::Existing entries are read from (it may be
// `target` itself). Nothing at `target` changes unless this returns true.
bool writeArchiveAtomically(const Path &target, const std::vector<NewEntry> &entries,
                            const Path *from, const ProgressFn &progress, std::string *error,
                            FileSystem &fs = realFileSystem());

// ── Appending ───────────────────────────────────────────────────────────────────────────────

enum class AppendStatus {
    Appended,
    // Nothing was changed, and a full rewrite is the way to do it: the file has other hard links
    // (a backup made by linking would change with it), or it is not a well-formed archive.
    NeedsRewrite,
    Cancelled, // rolled back
    Failed,    // rolled back, or (if even that failed) left with its journal for recovery
};

struct AppendRequest
{
    std::vector<NewEntry> add;         // Bytes, File or Generated; replaces a listed entry of that name
    std::vector<std::string> remove;   // names dropped from the directory (their bytes stay, dead)
};

AppendStatus appendEntries(const Path &archive, const AppendRequest &request,
                           const ProgressFn &progress, std::string *error,
                           FileSystem &fs = realFileSystem());

enum class RecoveryStatus {
    Clean,       // no interrupted append
    RolledBack,  // the archive is back to its exact bytes from before the interrupted append
    StaleJournal,// the journal was never completed, so the archive was never touched; removed
    Failed,      // could not restore; the journal is kept and `error` says why
};

Path journalPathFor(const Path &archive);
RecoveryStatus recoverInterruptedAppend(const Path &archive, std::string *error,
                                        FileSystem &fs = realFileSystem());

// ── Small helpers shared with the tests ─────────────────────────────────────────────────────

std::uint32_t crc32Of(const void *data, std::size_t size, std::uint32_t crc = 0);
// The current local time as MS-DOS date and time fields.
void dosNow(std::uint16_t *time, std::uint16_t *date);

namespace testing {
// Writes zip64 records for every entry and the end record even when nothing needs them, so the
// zip64 paths are exercised without 4 GiB of test data. Off outside tests.
void setForceZip64(bool force);
} // namespace testing

} // namespace drift::zipstore
