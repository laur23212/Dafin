#include "core/base/zip/ZipStore.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <ctime>
#include <random>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace drift::zipstore {
namespace {

constexpr std::uint32_t kLocalSig = 0x04034b50;
constexpr std::uint32_t kCentralSig = 0x02014b50;
constexpr std::uint32_t kEndSig = 0x06054b50;
constexpr std::uint32_t kEnd64Sig = 0x06064b50;
constexpr std::uint32_t kLocator64Sig = 0x07064b50;
constexpr std::size_t kLocalSize = 30;
constexpr std::size_t kCentralSize = 46;
constexpr std::size_t kEndSize = 22;
constexpr std::size_t kEnd64Size = 56;
constexpr std::size_t kLocatorSize = 20;
constexpr std::uint64_t kMax32 = 0xFFFFFFFFull;
constexpr std::uint16_t kMax16 = 0xFFFF;
constexpr std::uint16_t kZip64ExtraId = 0x0001;
constexpr std::uint16_t kFlagUtf8 = 0x0800;
constexpr std::uint16_t kFlagDescriptor = 0x0008;
constexpr std::size_t kChunk = 1 << 20;
// A central directory is ~50 bytes per entry plus the name; this is millions of entries.
constexpr std::uint64_t kMaxCentralDir = 1ull << 30;

std::atomic<bool> g_forceZip64{false};

bool fail(std::string *error, std::string message)
{
    if (error)
        *error = std::move(message);
    return false;
}

std::uint16_t get16(const unsigned char *p) { return std::uint16_t(p[0] | (p[1] << 8)); }
std::uint32_t get32(const unsigned char *p)
{
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16)
           | (std::uint32_t(p[3]) << 24);
}
std::uint64_t get64(const unsigned char *p) { return std::uint64_t(get32(p)) | (std::uint64_t(get32(p + 4)) << 32); }

void put16(std::string &out, std::uint16_t v)
{
    out.push_back(char(v & 0xff));
    out.push_back(char(v >> 8));
}
void put32(std::string &out, std::uint32_t v)
{
    for (int s = 0; s < 32; s += 8)
        out.push_back(char((v >> s) & 0xff));
}
void put64(std::string &out, std::uint64_t v)
{
    put32(out, std::uint32_t(v & kMax32));
    put32(out, std::uint32_t(v >> 32));
}
// ── Inflate, streaming ──────────────────────────────────────────────────────────────────────

class Inflater
{
public:
    Inflater() { m_ok = inflateInit2(&m_stream, -MAX_WBITS) == Z_OK; }
    ~Inflater()
    {
        if (m_ok)
            inflateEnd(&m_stream);
    }
    Inflater(const Inflater &) = delete;
    Inflater &operator=(const Inflater &) = delete;

    // Feeds compressed bytes; every decompressed chunk goes to `out`. False on a corrupt stream,
    // on output past `limit`, or when `out` asks to stop.
    bool feed(const char *data, std::size_t size, std::uint64_t limit, const SinkFn &out,
              std::string *error)
    {
        if (!m_ok)
            return fail(error, "cannot start the decompressor");
        if (m_done)
            return size == 0 || fail(error, "data after the end of a compressed entry");
        m_stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data));
        m_stream.avail_in = uInt(size);
        do {
            m_stream.next_out = reinterpret_cast<Bytef *>(m_buffer.data());
            m_stream.avail_out = uInt(m_buffer.size());
            const int rc = inflate(&m_stream, Z_NO_FLUSH);
            if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR)
                return fail(error, "compressed data is corrupt");
            const std::size_t have = m_buffer.size() - m_stream.avail_out;
            m_produced += have;
            if (m_produced > limit)
                return fail(error, "entry is larger than its directory says");
            if (have > 0 && !out(m_buffer.data(), have))
                return fail(error, "cancelled");
            if (rc == Z_STREAM_END) {
                m_done = true;
                return m_stream.avail_in == 0 || fail(error, "data after the end of a compressed entry");
            }
            // Output space left over means inflate took all the input it could use.
        } while (m_stream.avail_out == 0);
        return true;
    }
    bool finished() const { return m_done; }

private:
    z_stream m_stream{};
    std::array<char, 1 << 16> m_buffer{};
    std::uint64_t m_produced = 0;
    bool m_ok = false;
    bool m_done = false;
};

// ── Directory parsing ───────────────────────────────────────────────────────────────────────

struct ZipEnd
{
    std::uint64_t entries = 0;
    std::uint64_t cdSize = 0;
    std::uint64_t cdOffset = 0;
    std::uint64_t limit = 0; // the directory must end at or before this offset
    bool zip64 = false;
};

std::optional<ZipEnd> findEnd(FileHandle &file, std::uint64_t fileSize, std::string *error)
{
    if (fileSize < kEndSize) {
        fail(error, "not a ZIP archive (too short)");
        return std::nullopt;
    }
    const std::uint64_t scan = std::min<std::uint64_t>(fileSize, kEndSize + 0xFFFF);
    std::string tail(std::size_t(scan), '\0');
    if (!file.readAt(fileSize - scan, tail.data(), tail.size())) {
        fail(error, "cannot read the end of the archive");
        return std::nullopt;
    }
    const auto *t = reinterpret_cast<const unsigned char *>(tail.data());
    // The end record nearest the end of the file whose comment runs exactly to the end; failing
    // that, the nearest one that fits (an archive with junk after it).
    std::optional<std::size_t> exact, loose;
    for (std::size_t i = tail.size() - kEndSize + 1; i-- > 0;) {
        if (get32(t + i) != kEndSig)
            continue;
        const std::size_t end = i + kEndSize + get16(t + i + 20);
        if (end == tail.size()) {
            exact = i;
            break;
        }
        if (end < tail.size() && !loose)
            loose = i;
    }
    const std::optional<std::size_t> at = exact ? exact : loose;
    if (!at) {
        fail(error, "not a ZIP archive (no end record)");
        return std::nullopt;
    }
    const unsigned char *e = t + *at;
    const std::uint64_t endOffset = fileSize - scan + *at;
    ZipEnd end;
    const std::uint16_t disk = get16(e + 4), cdDisk = get16(e + 6);
    end.entries = get16(e + 10);
    end.cdSize = get32(e + 12);
    end.cdOffset = get32(e + 16);
    end.limit = endOffset;

    if (endOffset >= kLocatorSize) {
        unsigned char loc[kLocatorSize];
        if (file.readAt(endOffset - kLocatorSize, loc, sizeof(loc)) && get32(loc) == kLocator64Sig) {
            const std::uint64_t end64At = get64(loc + 8);
            unsigned char e64[kEnd64Size];
            if (get32(loc + 4) != 0 || get32(loc + 16) > 1) {
                fail(error, "multi-disk ZIP archives are not supported");
                return std::nullopt;
            }
            if (end64At + kEnd64Size > endOffset - kLocatorSize || !file.readAt(end64At, e64, sizeof(e64))
                || get32(e64) != kEnd64Sig) {
                fail(error, "the archive's zip64 end record is damaged");
                return std::nullopt;
            }
            if (get32(e64 + 16) != 0 || get32(e64 + 20) != 0) {
                fail(error, "multi-disk ZIP archives are not supported");
                return std::nullopt;
            }
            end.entries = get64(e64 + 32);
            end.cdSize = get64(e64 + 40);
            end.cdOffset = get64(e64 + 48);
            end.limit = end64At;
            end.zip64 = true;
        }
    }
    if (!end.zip64 && (disk != 0 || cdDisk != 0)) {
        fail(error, "multi-disk ZIP archives are not supported");
        return std::nullopt;
    }
    if (end.cdOffset > end.limit || end.cdSize > end.limit - end.cdOffset) {
        fail(error, "the archive's central directory lies outside the file");
        return std::nullopt;
    }
    if (end.cdSize > kMaxCentralDir || end.entries > end.cdSize / kCentralSize) {
        fail(error, "the archive's central directory is implausible");
        return std::nullopt;
    }
    return end;
}

// path::string() throws on Windows for names the ANSI code page lacks; messages want UTF-8.
std::string displayName(const Path &p)
{
    const std::u8string u = p.filename().u8string();
    return std::string(u.begin(), u.end());
}

Path parentOf(const Path &p) { return p.has_parent_path() ? p.parent_path() : Path("."); }

// A sibling of `p` named "<p's name><suffix>", built natively (no narrow round trip).
Path siblingWithSuffix(const Path &p, const std::string &suffix)
{
    Path name = p.filename();
    name += suffix;
    return parentOf(p) / name;
}

std::uint64_t localHeaderSize(const Entry &entry, bool zip64)
{
    return kLocalSize + entry.name.size() + (zip64 ? 20 : 0);
}

bool entryNeedsZip64(std::uint64_t size, std::uint64_t compressed, std::uint64_t offset)
{
    return g_forceZip64.load(std::memory_order_relaxed) || size >= kMax32 || compressed >= kMax32
           || offset >= kMax32;
}

} // namespace

// ── Public helpers ──────────────────────────────────────────────────────────────────────────

std::uint32_t crc32Of(const void *data, std::size_t size, std::uint32_t crc)
{
    const auto *p = static_cast<const Bytef *>(data);
    uLong c = crc;
    while (size > 0) {
        const uInt n = uInt(std::min<std::size_t>(size, 1u << 30));
        c = ::crc32(c, p, n);
        p += n;
        size -= n;
    }
    return std::uint32_t(c);
}

void dosNow(std::uint16_t *time, std::uint16_t *date)
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    const int year = std::max(1980, local.tm_year + 1900);
    *time = std::uint16_t((local.tm_hour << 11) | (local.tm_min << 5) | (local.tm_sec / 2));
    *date = std::uint16_t(((year - 1980) << 9) | ((local.tm_mon + 1) << 5) | local.tm_mday);
}

namespace testing {
void setForceZip64(bool force) { g_forceZip64.store(force); }
} // namespace testing

bool isSafeName(std::string_view name)
{
    if (name.empty() || name.size() > 4096)
        return false;
    if (name.front() == '/' || name.find('\\') != std::string_view::npos
        || name.find(':') != std::string_view::npos || name.find('\0') != std::string_view::npos)
        return false;
    std::size_t start = 0;
    while (start <= name.size()) {
        const std::size_t slash = name.find('/', start);
        const std::string_view segment =
            name.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start);
        if (segment == "." || segment == "..")
            return false;
        // Empty only as the trailing slash of a directory entry.
        if (segment.empty() && slash != std::string_view::npos)
            return false;
        if (slash == std::string_view::npos)
            break;
        start = slash + 1;
    }
    return true;
}

const Entry *Directory::find(std::string_view name) const
{
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
        if (it->name == name)
            return &*it;
    }
    return nullptr;
}

std::uint64_t Directory::liveBytes() const
{
    std::uint64_t live = centralDirSize + kEndSize + (zip64 ? kEnd64Size + kLocatorSize : 0);
    for (const Entry &entry : entries)
        live += localHeaderSize(entry, false) + entry.compressedSize;
    return live;
}

// ── Reading ─────────────────────────────────────────────────────────────────────────────────

std::optional<Directory> readDirectory(FileHandle &file, std::string *error)
{
    const std::optional<std::uint64_t> fileSize = file.size();
    if (!fileSize) {
        fail(error, "cannot read the archive's size");
        return std::nullopt;
    }
    const std::optional<ZipEnd> end = findEnd(file, *fileSize, error);
    if (!end)
        return std::nullopt;

    std::string cd(std::size_t(end->cdSize), '\0');
    if (!cd.empty() && !file.readAt(end->cdOffset, cd.data(), cd.size())) {
        fail(error, "cannot read the archive's central directory");
        return std::nullopt;
    }

    Directory dir;
    dir.centralDirOffset = end->cdOffset;
    dir.centralDirSize = end->cdSize;
    dir.fileSize = *fileSize;
    dir.zip64 = end->zip64;
    dir.entries.reserve(std::size_t(end->entries));

    const auto *p = reinterpret_cast<const unsigned char *>(cd.data());
    std::size_t pos = 0;
    for (std::uint64_t i = 0; i < end->entries; ++i) {
        if (cd.size() - pos < kCentralSize || get32(p + pos) != kCentralSig) {
            fail(error, "the archive's central directory is damaged");
            return std::nullopt;
        }
        const unsigned char *h = p + pos;
        Entry entry;
        entry.versionMadeBy = get16(h + 4);
        entry.flags = get16(h + 8);
        entry.method = get16(h + 10);
        entry.dosTime = get16(h + 12);
        entry.dosDate = get16(h + 14);
        entry.crc32 = get32(h + 16);
        entry.compressedSize = get32(h + 20);
        entry.size = get32(h + 24);
        const std::size_t nameLen = get16(h + 28), extraLen = get16(h + 30), commentLen = get16(h + 32);
        const std::uint16_t disk = get16(h + 34);
        entry.externalAttributes = get32(h + 38);
        entry.localHeaderOffset = get32(h + 42);
        if (cd.size() - pos - kCentralSize < nameLen + extraLen + commentLen) {
            fail(error, "the archive's central directory is damaged");
            return std::nullopt;
        }
        entry.name.assign(reinterpret_cast<const char *>(h + kCentralSize), nameLen);

        // zip64 extra: only the fields whose 32-bit slot is saturated, in this order.
        const unsigned char *extra = h + kCentralSize + nameLen;
        std::size_t x = 0;
        while (x + 4 <= extraLen) {
            const std::uint16_t id = get16(extra + x), len = get16(extra + x + 2);
            if (x + 4 + len > extraLen)
                break;
            if (id == kZip64ExtraId) {
                const unsigned char *f = extra + x + 4;
                std::size_t left = len;
                const auto take64 = [&](std::uint64_t &field) {
                    if (left < 8)
                        return false;
                    field = get64(f);
                    f += 8;
                    left -= 8;
                    return true;
                };
                if ((entry.size == kMax32 && !take64(entry.size))
                    || (entry.compressedSize == kMax32 && !take64(entry.compressedSize))
                    || (entry.localHeaderOffset == kMax32 && !take64(entry.localHeaderOffset))) {
                    fail(error, "the archive's zip64 data is damaged");
                    return std::nullopt;
                }
            }
            x += 4 + len;
        }
        if (disk != 0 && disk != kMax16) {
            fail(error, "multi-disk ZIP archives are not supported");
            return std::nullopt;
        }
        // Every entry's header and data lie before the directory.
        if (entry.localHeaderOffset > end->cdOffset
            || entry.compressedSize > end->cdOffset - entry.localHeaderOffset) {
            fail(error, "an entry of the archive lies outside it");
            return std::nullopt;
        }
        dir.entries.push_back(std::move(entry));
        pos += kCentralSize + nameLen + extraLen + commentLen;
    }
    return dir;
}

std::optional<Directory> readDirectory(const Path &archive, std::string *error, FileSystem &fs)
{
    std::unique_ptr<FileHandle> file = fs.open(archive, OpenMode::Read, error);
    if (!file)
        return std::nullopt;
    return readDirectory(*file, error);
}

std::optional<std::uint64_t> dataOffset(FileHandle &file, const Directory &dir, const Entry &entry,
                                        std::string *error)
{
    unsigned char h[kLocalSize];
    if (!file.readAt(entry.localHeaderOffset, h, sizeof(h)) || get32(h) != kLocalSig) {
        fail(error, "the local header of " + entry.name + " is damaged");
        return std::nullopt;
    }
    const std::uint64_t at = entry.localHeaderOffset + kLocalSize + get16(h + 26) + get16(h + 28);
    if (at > dir.centralDirOffset || entry.compressedSize > dir.centralDirOffset - at) {
        fail(error, entry.name + " runs past the end of the archive's data");
        return std::nullopt;
    }
    return at;
}

std::optional<ByteRange> storedRange(FileHandle &file, const Directory &dir, const Entry &entry,
                                     std::string *error)
{
    if (entry.method != kMethodStored || entry.isEncrypted() || entry.compressedSize != entry.size) {
        fail(error, entry.name + " is not stored uncompressed");
        return std::nullopt;
    }
    const std::optional<std::uint64_t> at = dataOffset(file, dir, entry, error);
    if (!at)
        return std::nullopt;
    return ByteRange{*at, entry.size};
}

namespace {

// Streams the raw (stored) bytes of an entry through `raw`, and its uncompressed bytes through
// `plain`; checks size and CRC at the end. Either callback may be empty.
bool walkEntry(FileHandle &file, const Directory &dir, const Entry &entry, const SinkFn &raw,
               const SinkFn &plain, std::string *error)
{
    if (entry.isEncrypted())
        return fail(error, entry.name + " is encrypted");
    if (entry.method != kMethodStored && entry.method != kMethodDeflate)
        return fail(error, entry.name + " uses an unsupported compression method");
    if (entry.method == kMethodStored && entry.compressedSize != entry.size)
        return fail(error, "the sizes of " + entry.name + " disagree");
    const std::optional<std::uint64_t> at = dataOffset(file, dir, entry, error);
    if (!at)
        return false;

    std::uint32_t crc = 0;
    std::uint64_t produced = 0;
    const SinkFn countPlain = [&](const char *data, std::size_t size) {
        crc = crc32Of(data, size, crc);
        produced += size;
        return !plain || plain(data, size);
    };

    Inflater inflater;
    std::string chunk;
    std::uint64_t remaining = entry.compressedSize;
    std::uint64_t offset = *at;
    while (remaining > 0) {
        const std::size_t n = std::size_t(std::min<std::uint64_t>(remaining, kChunk));
        chunk.resize(n);
        if (!file.readAt(offset, chunk.data(), n))
            return fail(error, "cannot read " + entry.name);
        if (raw && !raw(chunk.data(), n))
            return fail(error, "cancelled");
        if (entry.method == kMethodStored) {
            if (!countPlain(chunk.data(), n))
                return fail(error, "cancelled");
        } else if (!inflater.feed(chunk.data(), n, entry.size, countPlain, error)) {
            return false;
        }
        remaining -= n;
        offset += n;
    }
    if (entry.method == kMethodDeflate && !inflater.finished() && !(entry.size == 0 && entry.compressedSize == 0))
        return fail(error, entry.name + " is truncated");
    if (produced != entry.size)
        return fail(error, "the size of " + entry.name + " is wrong");
    if (crc != entry.crc32)
        return fail(error, entry.name + " is corrupt (checksum mismatch)");
    return true;
}

} // namespace

bool readEntry(FileHandle &file, const Directory &dir, const Entry &entry, const SinkFn &sink,
               std::string *error)
{
    return walkEntry(file, dir, entry, {}, sink, error);
}

std::optional<std::string> readEntryToMemory(FileHandle &file, const Directory &dir,
                                             const Entry &entry, std::uint64_t maxSize,
                                             std::string *error)
{
    if (entry.size > maxSize) {
        fail(error, entry.name + " is too large");
        return std::nullopt;
    }
    std::string out;
    out.reserve(std::size_t(entry.size));
    if (!readEntry(file, dir, entry,
                   [&](const char *data, std::size_t size) {
                       out.append(data, size);
                       return true;
                   },
                   error))
        return std::nullopt;
    return out;
}

bool verifyAll(FileHandle &file, const Directory &dir, const ProgressFn &progress, std::string *error)
{
    std::uint64_t total = 0, done = 0;
    for (const Entry &entry : dir.entries)
        total += entry.compressedSize;
    for (const Entry &entry : dir.entries) {
        if (entry.isDirectory() && entry.size == 0)
            continue;
        if (!walkEntry(file, dir, entry,
                       [&](const char *, std::size_t size) {
                           done += size;
                           return !progress || progress(done, total);
                       },
                       {}, error))
            return false;
    }
    return true;
}

// ── Writing ─────────────────────────────────────────────────────────────────────────────────

NewEntry NewEntry::fromBytes(std::string name, std::string bytes, bool deflate)
{
    NewEntry e;
    e.name = std::move(name);
    e.source = Source::Bytes;
    e.bytes = std::move(bytes);
    e.deflate = deflate;
    return e;
}

NewEntry NewEntry::fromFile(std::string name, Path file)
{
    NewEntry e;
    e.name = std::move(name);
    e.source = Source::File;
    e.file = std::move(file);
    return e;
}

NewEntry NewEntry::fromExisting(const Entry &entry, std::string newName)
{
    NewEntry e;
    e.name = newName.empty() ? entry.name : std::move(newName);
    e.source = Source::Existing;
    e.existing = entry;
    return e;
}

NewEntry NewEntry::generated(std::string name, std::function<std::optional<std::string>()> generate,
                             bool deflate)
{
    NewEntry e;
    e.name = std::move(name);
    e.source = Source::Generated;
    e.generate = std::move(generate);
    e.deflate = deflate;
    return e;
}

namespace {

std::optional<std::string> deflateBytes(const std::string &raw)
{
    z_stream s{};
    if (deflateInit2(&s, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return std::nullopt;
    std::string out(deflateBound(&s, uLong(raw.size())), '\0');
    s.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(raw.data()));
    s.avail_in = uInt(raw.size());
    s.next_out = reinterpret_cast<Bytef *>(out.data());
    s.avail_out = uInt(out.size());
    const int rc = deflate(&s, Z_FINISH);
    const std::size_t produced = out.size() - s.avail_out;
    deflateEnd(&s);
    if (rc != Z_STREAM_END)
        return std::nullopt;
    out.resize(produced);
    return out;
}

// Writes entries from `position` on and never below `floor` — the append's promise not to touch
// a byte of what was there — then the central directory and end records.
class ArchiveWriter
{
public:
    ArchiveWriter(FileHandle &out, std::uint64_t position, std::uint64_t floor, FileSystem &fs)
        : m_out(out), m_pos(position), m_floor(floor), m_fs(fs)
    {
        dosNow(&m_time, &m_date);
    }

    std::uint64_t position() const { return m_pos; }
    const std::vector<Entry> &written() const { return m_written; }

    // `from` / `fromDir`: the archive Existing entries come from.
    bool add(const NewEntry &entry, FileHandle *from, const Directory *fromDir,
             const std::function<bool(std::uint64_t)> &advance, std::string *error)
    {
        if (entry.name.empty() || entry.name.size() > kMax16)
            return fail(error, "invalid name in the archive: " + entry.name);
        switch (entry.source) {
        case NewEntry::Source::Bytes:
            return addBytes(entry, advance, error);
        case NewEntry::Source::Generated: {
            std::optional<std::string> bytes = entry.generate ? entry.generate() : std::nullopt;
            if (!bytes)
                return fail(error, "cannot produce " + entry.name);
            NewEntry made = entry;
            made.source = NewEntry::Source::Bytes;
            made.bytes = std::move(*bytes);
            return addBytes(made, advance, error);
        }
        case NewEntry::Source::File:
            return addFile(entry, advance, error);
        case NewEntry::Source::Existing:
            if (!from || !fromDir)
                return fail(error, "no archive to copy " + entry.name + " from");
            return addExisting(entry, *from, *fromDir, advance, error);
        }
        return false;
    }

    bool finish(const std::vector<Entry> &listed, std::string *error)
    {
        const std::uint64_t cdOffset = m_pos;
        std::string cd;
        for (const Entry &e : listed) {
            const bool bigSize = g_forceZip64 || e.size >= kMax32;
            const bool bigCompressed = g_forceZip64 || e.compressedSize >= kMax32;
            const bool bigOffset = g_forceZip64 || e.localHeaderOffset >= kMax32;
            std::string extra;
            if (bigSize || bigCompressed || bigOffset) {
                put16(extra, kZip64ExtraId);
                put16(extra, std::uint16_t(8 * (int(bigSize) + int(bigCompressed) + int(bigOffset))));
                if (bigSize)
                    put64(extra, e.size);
                if (bigCompressed)
                    put64(extra, e.compressedSize);
                if (bigOffset)
                    put64(extra, e.localHeaderOffset);
            }
            put32(cd, kCentralSig);
            put16(cd, e.versionMadeBy ? e.versionMadeBy : std::uint16_t((3 << 8) | 45));
            put16(cd, extra.empty() ? 20 : 45);
            put16(cd, std::uint16_t(e.flags & ~kFlagDescriptor));
            put16(cd, e.method);
            put16(cd, e.dosTime);
            put16(cd, e.dosDate);
            put32(cd, e.crc32);
            put32(cd, bigCompressed ? std::uint32_t(kMax32) : std::uint32_t(e.compressedSize));
            put32(cd, bigSize ? std::uint32_t(kMax32) : std::uint32_t(e.size));
            put16(cd, std::uint16_t(e.name.size()));
            put16(cd, std::uint16_t(extra.size()));
            put16(cd, 0); // comment
            put16(cd, 0); // disk
            put16(cd, 0); // internal attributes
            put32(cd, e.externalAttributes);
            put32(cd, bigOffset ? std::uint32_t(kMax32) : std::uint32_t(e.localHeaderOffset));
            cd += e.name;
            cd += extra;
        }
        const std::uint64_t cdSize = cd.size();
        const bool zip64 = g_forceZip64 || listed.size() >= kMax16 || cdSize >= kMax32 || cdOffset >= kMax32;
        if (zip64) {
            const std::uint64_t end64At = cdOffset + cdSize;
            put32(cd, kEnd64Sig);
            put64(cd, kEnd64Size - 12);
            put16(cd, (3 << 8) | 45);
            put16(cd, 45);
            put32(cd, 0);
            put32(cd, 0);
            put64(cd, listed.size());
            put64(cd, listed.size());
            put64(cd, cdSize);
            put64(cd, cdOffset);
            put32(cd, kLocator64Sig);
            put32(cd, 0);
            put64(cd, end64At);
            put32(cd, 1);
        }
        put32(cd, kEndSig);
        put16(cd, 0);
        put16(cd, 0);
        const std::uint16_t count = zip64 && listed.size() >= kMax16 ? kMax16 : std::uint16_t(listed.size());
        put16(cd, count);
        put16(cd, count);
        put32(cd, zip64 && cdSize >= kMax32 ? std::uint32_t(kMax32) : std::uint32_t(cdSize));
        put32(cd, zip64 && (cdOffset >= kMax32 || g_forceZip64) ? std::uint32_t(kMax32)
                                                                 : std::uint32_t(cdOffset));
        put16(cd, 0); // comment
        return write(cd.data(), cd.size(), error);
    }

private:
    bool write(const void *data, std::size_t size, std::string *error)
    {
        if (m_pos < m_floor)
            return fail(error, "internal error: write below the protected part of the archive");
        if (!m_out.writeAt(m_pos, data, size))
            return fail(error, "cannot write the archive (disk full?)");
        m_pos += size;
        return true;
    }

    bool patch(std::uint64_t at, const std::string &bytes, std::string *error)
    {
        if (at < m_floor)
            return fail(error, "internal error: write below the protected part of the archive");
        if (!m_out.writeAt(at, bytes.data(), bytes.size()))
            return fail(error, "cannot write the archive (disk full?)");
        return true;
    }

    // The local header; sizes known up front, CRC patched at +14 when it isn't.
    bool header(Entry &e, bool zip64, std::string *error)
    {
        e.localHeaderOffset = m_pos;
        std::string h;
        put32(h, kLocalSig);
        put16(h, zip64 ? 45 : 20);
        put16(h, std::uint16_t(e.flags & ~kFlagDescriptor));
        put16(h, e.method);
        put16(h, e.dosTime);
        put16(h, e.dosDate);
        put32(h, e.crc32);
        put32(h, zip64 ? std::uint32_t(kMax32) : std::uint32_t(e.compressedSize));
        put32(h, zip64 ? std::uint32_t(kMax32) : std::uint32_t(e.size));
        put16(h, std::uint16_t(e.name.size()));
        put16(h, zip64 ? 20 : 0);
        h += e.name;
        if (zip64) {
            put16(h, kZip64ExtraId);
            put16(h, 16);
            put64(h, e.size);
            put64(h, e.compressedSize);
        }
        return write(h.data(), h.size(), error);
    }

    Entry fresh(const NewEntry &n) const
    {
        Entry e;
        e.name = n.name;
        e.flags = kFlagUtf8;
        e.dosTime = n.dosTime || n.dosDate ? n.dosTime : m_time;
        e.dosDate = n.dosTime || n.dosDate ? n.dosDate : m_date;
        e.versionMadeBy = (3 << 8) | 45;
        e.externalAttributes = e.isDirectory() ? (040755u << 16) | 0x10 : (0100644u << 16);
        return e;
    }

    bool addBytes(const NewEntry &n, const std::function<bool(std::uint64_t)> &advance, std::string *error)
    {
        Entry e = fresh(n);
        e.size = n.bytes.size();
        e.crc32 = crc32Of(n.bytes.data(), n.bytes.size());
        std::string packed;
        const std::string *body = &n.bytes;
        if (n.deflate && !n.bytes.empty()) {
            std::optional<std::string> d = deflateBytes(n.bytes);
            if (!d)
                return fail(error, "cannot compress " + n.name);
            packed = std::move(*d);
            body = &packed;
            e.method = kMethodDeflate;
        }
        e.compressedSize = body->size();
        const bool zip64 = entryNeedsZip64(e.size, e.compressedSize, m_pos);
        if (!header(e, zip64, error) || !write(body->data(), body->size(), error))
            return false;
        m_written.push_back(e);
        return !advance || advance(e.size) || fail(error, "cancelled");
    }

    bool addFile(const NewEntry &n, const std::function<bool(std::uint64_t)> &advance, std::string *error)
    {
        std::unique_ptr<FileHandle> in = m_fs.open(n.file, OpenMode::Read, error);
        if (!in)
            return false;
        const std::optional<std::uint64_t> size = in->size();
        if (!size)
            return fail(error, "cannot read the size of " + displayName(n.file));
        Entry e = fresh(n);
        e.size = e.compressedSize = *size;
        const bool zip64 = entryNeedsZip64(e.size, e.compressedSize, m_pos);
        if (!header(e, zip64, error))
            return false;
        std::string chunk;
        std::uint64_t done = 0;
        std::uint32_t crc = 0;
        while (done < e.size) {
            const std::size_t len = std::size_t(std::min<std::uint64_t>(e.size - done, kChunk));
            chunk.resize(len);
            if (!in->readAt(done, chunk.data(), len))
                return fail(error, displayName(n.file) + " changed or could not be read while saving");
            crc = crc32Of(chunk.data(), len, crc);
            if (n.observe)
                n.observe(chunk.data(), len);
            if (!write(chunk.data(), len, error))
                return false;
            done += len;
            if (advance && !advance(len))
                return fail(error, "cancelled");
        }
        e.crc32 = crc;
        std::string c;
        put32(c, crc);
        if (!patch(e.localHeaderOffset + 14, c, error))
            return false;
        m_written.push_back(e);
        return true;
    }

    bool addExisting(const NewEntry &n, FileHandle &from, const Directory &fromDir,
                     const std::function<bool(std::uint64_t)> &advance, std::string *error)
    {
        Entry e = n.existing;
        e.name = n.name;
        e.flags &= std::uint16_t(~kFlagDescriptor);
        if (e.isEncrypted() || (e.method != kMethodStored && e.method != kMethodDeflate))
            return fail(error, "cannot copy " + e.name + ": unsupported entry");
        const bool zip64 = entryNeedsZip64(e.size, e.compressedSize, m_pos);
        if (!header(e, zip64, error))
            return false;
        // Raw bytes go straight across; the plain side only feeds the CRC check.
        std::string writeError;
        const bool ok = walkEntry(from, fromDir, n.existing,
                                  [&](const char *data, std::size_t size) {
                                      if (!write(data, size, &writeError))
                                          return false;
                                      return !advance || advance(size);
                                  },
                                  {}, error);
        if (!ok) {
            if (!writeError.empty() && error)
                *error = writeError;
            return false;
        }
        m_written.push_back(e);
        return true;
    }

    FileHandle &m_out;
    std::uint64_t m_pos;
    std::uint64_t m_floor;
    FileSystem &m_fs;
    std::uint16_t m_time = 0, m_date = 0;
    std::vector<Entry> m_written;
};

std::string randomSuffix()
{
    static std::atomic<unsigned> counter{0};
    std::random_device rd;
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::uint64_t mix = (std::uint64_t(rd()) << 32) ^ std::uint64_t(now) ^ counter.fetch_add(1);
    static const char hex[] = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 12; ++i)
        s.push_back(hex[(mix >> (i * 4)) & 0xf]);
    return s;
}

std::uint64_t totalOf(const std::vector<NewEntry> &entries, FileSystem &fs)
{
    std::uint64_t total = 0;
    for (const NewEntry &e : entries) {
        switch (e.source) {
        case NewEntry::Source::Bytes:
            total += e.bytes.size();
            break;
        case NewEntry::Source::Generated:
            break;
        case NewEntry::Source::Existing:
            total += e.existing.compressedSize;
            break;
        case NewEntry::Source::File:
            if (auto h = fs.open(e.file, OpenMode::Read, nullptr))
                total += h->size().value_or(0);
            break;
        }
    }
    return total;
}

bool checkUniqueNames(const std::vector<NewEntry> &entries, std::string *error)
{
    std::unordered_set<std::string> seen;
    for (const NewEntry &e : entries) {
        if (!seen.insert(e.name).second)
            return fail(error, "two entries named " + e.name);
    }
    return true;
}

} // namespace

bool writeArchiveAtomically(const Path &target, const std::vector<NewEntry> &entries,
                            const Path *from, const ProgressFn &progress, std::string *error,
                            FileSystem &fs)
{
    if (!checkUniqueNames(entries, error))
        return false;
    std::unique_ptr<FileHandle> source;
    std::optional<Directory> sourceDir;
    if (from) {
        source = fs.open(*from, OpenMode::Read, error);
        if (!source)
            return false;
        sourceDir = readDirectory(*source, error);
        if (!sourceDir)
            return false;
    }

    const Path parent = parentOf(target);
    const Path temp = siblingWithSuffix(target, ".dafin-tmp-" + randomSuffix());
    std::unique_ptr<FileHandle> out = fs.open(temp, OpenMode::CreateNew, error);
    if (!out)
        return false;

    const std::uint64_t total = totalOf(entries, fs);
    std::uint64_t done = 0;
    const auto advance = [&](std::uint64_t n) {
        done += n;
        return !progress || progress(done, total);
    };

    bool ok = true;
    ArchiveWriter writer(*out, 0, 0, fs);
    for (const NewEntry &entry : entries) {
        if (!writer.add(entry, source.get(), sourceDir ? &*sourceDir : nullptr, advance, error)) {
            ok = false;
            break;
        }
    }
    ok = ok && writer.finish(writer.written(), error);
    ok = ok && (out->sync() || fail(error, "cannot flush the new archive to disk"));
    out.reset();
    source.reset(); // Windows cannot replace a file this process still has open
    ok = ok && (fs.rename(temp, target) || fail(error, "cannot replace " + displayName(target)));
    if (!ok) {
        fs.remove(temp);
        return false;
    }
    fs.syncDirectory(parent);
    return true;
}

// ── Appending ───────────────────────────────────────────────────────────────────────────────
//
// Journal (fixed size, little-endian):
//   0   "DAFINZJ1"
//   8   u64  length of the archive before the append
//   16  u32  number of bytes the tail check covers (≤ 64 KiB, ending at that length)
//   20  u32  CRC-32 of those bytes
//   24  u32  CRC-32 of bytes 0..23
//
// Order: journal written and flushed (and its directory entry flushed) → entries and the new
// directory written at and past the old length → archive flushed → journal removed (the commit)
// and its directory flushed. The append writes nothing below the old length, so truncating to it
// restores the old archive byte for byte, which is all recovery does.

namespace {

constexpr char kJournalMagic[8] = {'D', 'A', 'F', 'I', 'N', 'Z', 'J', '1'};
constexpr std::size_t kJournalSize = 28;
constexpr std::uint64_t kTailCheck = 64 * 1024;

std::optional<std::uint32_t> tailCrc(FileHandle &file, std::uint64_t length, std::uint32_t *tailLen)
{
    *tailLen = std::uint32_t(std::min<std::uint64_t>(length, kTailCheck));
    std::string tail(*tailLen, '\0');
    if (*tailLen > 0 && !file.readAt(length - *tailLen, tail.data(), tail.size()))
        return std::nullopt;
    return crc32Of(tail.data(), tail.size());
}


// Back to the old bytes and the journal gone; false leaves the journal for the next open.
bool rollBack(FileSystem &fs, FileHandle &archive, const Path &archivePath, std::uint64_t oldLength)
{
    if (!archive.truncate(oldLength) || !archive.sync())
        return false;
    if (!fs.remove(journalPathFor(archivePath)))
        return false;
    fs.syncDirectory(parentOf(archivePath));
    return true;
}

} // namespace

Path journalPathFor(const Path &archive)
{
    return siblingWithSuffix(archive, ".dafin-journal");
}

AppendStatus appendEntries(const Path &archivePath, const AppendRequest &request,
                           const ProgressFn &progress, std::string *error, FileSystem &fs)
{
    for (const NewEntry &entry : request.add) {
        if (entry.source == NewEntry::Source::Existing) {
            fail(error, "an append cannot copy entries; they are kept in place");
            return AppendStatus::Failed;
        }
    }
    if (!checkUniqueNames(request.add, error))
        return AppendStatus::Failed;

    if (recoverInterruptedAppend(archivePath, error, fs) == RecoveryStatus::Failed)
        return AppendStatus::Failed;

    std::unique_ptr<FileHandle> archive = fs.open(archivePath, OpenMode::ReadWrite, error);
    if (!archive)
        return AppendStatus::Failed;
    if (archive->linkCount() > 1) {
        fail(error, "the archive has other hard links (a backup?); appending would change them too");
        return AppendStatus::NeedsRewrite;
    }
    std::string readError;
    const std::optional<Directory> dir = readDirectory(*archive, &readError);
    if (!dir) {
        fail(error, readError);
        return AppendStatus::NeedsRewrite;
    }
    const std::optional<std::uint64_t> oldLength = archive->size();
    std::uint32_t tailLen = 0;
    const std::optional<std::uint32_t> tail = oldLength ? tailCrc(*archive, *oldLength, &tailLen) : std::nullopt;
    if (!oldLength || !tail) {
        fail(error, "cannot read the archive");
        return AppendStatus::Failed;
    }

    // 1. The journal, durably, before the archive is touched.
    {
        std::string j(kJournalMagic, sizeof(kJournalMagic));
        put64(j, *oldLength);
        put32(j, tailLen);
        put32(j, *tail);
        put32(j, crc32Of(j.data(), j.size()));
        std::unique_ptr<FileHandle> journal = fs.open(journalPathFor(archivePath), OpenMode::CreateNew, error);
        if (!journal)
            return AppendStatus::Failed;
        const bool written = journal->writeAt(0, j.data(), j.size()) && journal->sync();
        journal.reset();
        if (!written || !fs.syncDirectory(parentOf(archivePath))) {
            fs.remove(journalPathFor(archivePath));
            fail(error, "cannot write the save journal");
            return AppendStatus::Failed;
        }
    }

    // 2. New entries and the new directory, all past the old end.
    std::uint64_t total = totalOf(request.add, fs), done = 0;
    bool cancelled = false;
    const auto advance = [&](std::uint64_t n) {
        done += n;
        if (progress && !progress(done, total))
            cancelled = true;
        return !cancelled;
    };
    ArchiveWriter writer(*archive, *oldLength, *oldLength, fs);
    bool ok = true;
    for (const NewEntry &entry : request.add) {
        if (!writer.add(entry, nullptr, nullptr, advance, error)) {
            ok = false;
            break;
        }
    }
    if (ok) {
        std::unordered_set<std::string> dropped(request.remove.begin(), request.remove.end());
        for (const NewEntry &entry : request.add)
            dropped.insert(entry.name);
        std::vector<Entry> listed;
        listed.reserve(dir->entries.size() + writer.written().size());
        for (const Entry &entry : dir->entries) {
            if (!dropped.count(entry.name))
                listed.push_back(entry);
        }
        listed.insert(listed.end(), writer.written().begin(), writer.written().end());
        ok = writer.finish(listed, error);
    }
    // 3. Durable, then 4. commit by removing the journal.
    ok = ok && (archive->sync() || fail(error, "cannot flush the archive to disk"));
    if (ok && fs.remove(journalPathFor(archivePath))) {
        fs.syncDirectory(parentOf(archivePath));
        return AppendStatus::Appended;
    }
    if (ok)
        fail(error, "cannot finish the save (journal could not be removed)");

    if (!rollBack(fs, *archive, archivePath, *oldLength)) {
        if (error)
            *error += " — the archive will be restored the next time it is opened";
        return AppendStatus::Failed;
    }
    return cancelled ? AppendStatus::Cancelled : AppendStatus::Failed;
}

RecoveryStatus recoverInterruptedAppend(const Path &archivePath, std::string *error, FileSystem &fs)
{
    const Path journalPath = journalPathFor(archivePath);
    if (!fs.exists(journalPath))
        return RecoveryStatus::Clean;

    std::string j(kJournalSize, '\0');
    bool intact = false;
    {
        std::unique_ptr<FileHandle> journal = fs.open(journalPath, OpenMode::Read, error);
        if (!journal)
            return RecoveryStatus::Failed;
        const std::optional<std::uint64_t> size = journal->size();
        intact = size && *size == kJournalSize && journal->readAt(0, j.data(), j.size())
                 && std::memcmp(j.data(), kJournalMagic, sizeof(kJournalMagic)) == 0
                 && crc32Of(j.data(), 24) == get32(reinterpret_cast<const unsigned char *>(j.data()) + 24);
    }
    if (!intact) {
        // Never completed, so the append never started writing: the archive is as it was.
        if (!fs.remove(journalPath)) {
            fail(error, "cannot remove an unfinished save journal");
            return RecoveryStatus::Failed;
        }
        fs.syncDirectory(parentOf(archivePath));
        return RecoveryStatus::StaleJournal;
    }

    const auto *p = reinterpret_cast<const unsigned char *>(j.data());
    const std::uint64_t oldLength = get64(p + 8);
    const std::uint32_t journaledTailLen = get32(p + 16);
    const std::uint32_t journaledTail = get32(p + 20);

    std::unique_ptr<FileHandle> archive = fs.open(archivePath, OpenMode::ReadWrite, error);
    if (!archive)
        return RecoveryStatus::Failed;
    const std::optional<std::uint64_t> size = archive->size();
    if (!size || *size < oldLength) {
        fail(error, "the archive is shorter than before the interrupted save; it was changed by "
                    "something else, so it is left as it is (journal: "
                        + displayName(journalPath) + ")");
        return RecoveryStatus::Failed;
    }
    std::uint32_t tailLen = 0;
    const std::optional<std::uint32_t> tail = tailCrc(*archive, oldLength, &tailLen);
    if (!tail || tailLen != journaledTailLen || *tail != journaledTail) {
        fail(error, "the archive no longer matches the interrupted save's journal; it is left as it "
                    "is (journal: "
                        + displayName(journalPath) + ")");
        return RecoveryStatus::Failed;
    }
    if (!rollBack(fs, *archive, archivePath, oldLength)) {
        fail(error, "cannot restore the archive after an interrupted save");
        return RecoveryStatus::Failed;
    }
    return RecoveryStatus::RolledBack;
}

// ── The real file system ────────────────────────────────────────────────────────────────────

namespace {

#ifdef _WIN32

class WinFile final : public FileHandle
{
public:
    explicit WinFile(HANDLE h) : m_h(h) {}
    ~WinFile() override { CloseHandle(m_h); }

    bool readAt(std::uint64_t offset, void *data, std::size_t size) override
    {
        auto *p = static_cast<char *>(data);
        while (size > 0) {
            OVERLAPPED o{};
            o.Offset = DWORD(offset & 0xFFFFFFFFu);
            o.OffsetHigh = DWORD(offset >> 32);
            DWORD got = 0;
            const DWORD want = DWORD(std::min<std::size_t>(size, 1u << 30));
            if (!ReadFile(m_h, p, want, &got, &o) || got == 0)
                return false;
            p += got;
            offset += got;
            size -= got;
        }
        return true;
    }
    bool writeAt(std::uint64_t offset, const void *data, std::size_t size) override
    {
        const auto *p = static_cast<const char *>(data);
        while (size > 0) {
            OVERLAPPED o{};
            o.Offset = DWORD(offset & 0xFFFFFFFFu);
            o.OffsetHigh = DWORD(offset >> 32);
            DWORD put = 0;
            const DWORD want = DWORD(std::min<std::size_t>(size, 1u << 30));
            if (!WriteFile(m_h, p, want, &put, &o) || put == 0)
                return false;
            p += put;
            offset += put;
            size -= put;
        }
        return true;
    }
    bool sync() override { return FlushFileBuffers(m_h) != 0; }
    bool truncate(std::uint64_t size) override
    {
        FILE_END_OF_FILE_INFO info{};
        info.EndOfFile.QuadPart = LONGLONG(size);
        return SetFileInformationByHandle(m_h, FileEndOfFileInfo, &info, sizeof(info)) != 0;
    }
    std::optional<std::uint64_t> size() override
    {
        LARGE_INTEGER s{};
        if (!GetFileSizeEx(m_h, &s))
            return std::nullopt;
        return std::uint64_t(s.QuadPart);
    }
    int linkCount() override
    {
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(m_h, &info))
            return 1;
        return int(info.nNumberOfLinks);
    }

private:
    HANDLE m_h;
};

class RealFileSystem final : public FileSystem
{
public:
    std::unique_ptr<FileHandle> open(const Path &path, OpenMode mode, std::string *error) override
    {
        DWORD access = GENERIC_READ, disposition = OPEN_EXISTING;
        switch (mode) {
        case OpenMode::Read:
            break;
        case OpenMode::ReadWrite:
            access |= GENERIC_WRITE;
            break;
        case OpenMode::CreateNew:
            access |= GENERIC_WRITE;
            disposition = CREATE_NEW;
            break;
        case OpenMode::CreateReplace:
            access |= GENERIC_WRITE;
            disposition = CREATE_ALWAYS;
            break;
        }
        // Readers share delete, so a save can rename over an archive being previewed.
        const DWORD share = mode == OpenMode::Read
                                ? FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                                : FILE_SHARE_READ;
        HANDLE h = CreateFileW(path.c_str(), access, share, nullptr, disposition,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            fail(error, "cannot open " + displayName(path));
            return nullptr;
        }
        return std::make_unique<WinFile>(h);
    }
    bool exists(const Path &path) override
    {
        return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }
    bool remove(const Path &path) override { return DeleteFileW(path.c_str()) != 0; }
    bool rename(const Path &from, const Path &to) override
    {
        return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
    bool syncDirectory(const Path &) override { return true; }
};

#else

// Offsets past what off_t holds (a 32-bit off_t somewhere) fail rather than wrap.
bool fitsOffset(std::uint64_t offset, std::size_t size)
{
    constexpr std::uint64_t kMaxOff = std::uint64_t(~(std::uint64_t(1) << (sizeof(off_t) * 8 - 1)));
    return offset <= kMaxOff && size <= kMaxOff - offset;
}

class PosixFile final : public FileHandle
{
public:
    explicit PosixFile(int fd) : m_fd(fd) {}
    ~PosixFile() override { ::close(m_fd); }

    bool readAt(std::uint64_t offset, void *data, std::size_t size) override
    {
        if (!fitsOffset(offset, size))
            return false;
        auto *p = static_cast<char *>(data);
        while (size > 0) {
            const ssize_t got = ::pread(m_fd, p, size, off_t(offset));
            if (got < 0 && errno == EINTR)
                continue;
            if (got <= 0)
                return false;
            p += got;
            offset += std::uint64_t(got);
            size -= std::size_t(got);
        }
        return true;
    }
    bool writeAt(std::uint64_t offset, const void *data, std::size_t size) override
    {
        if (!fitsOffset(offset, size))
            return false;
        const auto *p = static_cast<const char *>(data);
        while (size > 0) {
            const ssize_t put = ::pwrite(m_fd, p, size, off_t(offset));
            if (put < 0 && errno == EINTR)
                continue;
            if (put <= 0)
                return false;
            p += put;
            offset += std::uint64_t(put);
            size -= std::size_t(put);
        }
        return true;
    }
    bool sync() override
    {
#ifdef __APPLE__
        if (::fcntl(m_fd, F_FULLFSYNC) == 0)
            return true;
#endif
        return ::fsync(m_fd) == 0;
    }
    bool truncate(std::uint64_t size) override { return fitsOffset(size, 0) && ::ftruncate(m_fd, off_t(size)) == 0; }
    std::optional<std::uint64_t> size() override
    {
        struct stat st{};
        if (::fstat(m_fd, &st) != 0)
            return std::nullopt;
        return std::uint64_t(st.st_size);
    }
    int linkCount() override
    {
        struct stat st{};
        if (::fstat(m_fd, &st) != 0)
            return 1;
        return int(st.st_nlink);
    }

private:
    int m_fd;
};

class RealFileSystem final : public FileSystem
{
public:
    std::unique_ptr<FileHandle> open(const Path &path, OpenMode mode, std::string *error) override
    {
        int flags = O_CLOEXEC;
        switch (mode) {
        case OpenMode::Read:
            flags |= O_RDONLY;
            break;
        case OpenMode::ReadWrite:
            flags |= O_RDWR;
            break;
        case OpenMode::CreateNew:
            flags |= O_RDWR | O_CREAT | O_EXCL;
            break;
        case OpenMode::CreateReplace:
            flags |= O_RDWR | O_CREAT | O_TRUNC;
            break;
        }
        int fd;
        do {
            fd = ::open(path.c_str(), flags, 0644);
        } while (fd < 0 && errno == EINTR);
        if (fd < 0) {
            fail(error, "cannot open " + displayName(path) + ": " + std::strerror(errno));
            return nullptr;
        }
        return std::make_unique<PosixFile>(fd);
    }
    bool exists(const Path &path) override
    {
        struct stat st{};
        return ::stat(path.c_str(), &st) == 0;
    }
    bool remove(const Path &path) override { return ::unlink(path.c_str()) == 0; }
    bool rename(const Path &from, const Path &to) override
    {
        return ::rename(from.c_str(), to.c_str()) == 0;
    }
    bool syncDirectory(const Path &dir) override
    {
        const int fd = ::open(dir.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY);
        if (fd < 0)
            return false;
        const bool ok = ::fsync(fd) == 0;
        ::close(fd);
        return ok;
    }
};

#endif

} // namespace

FileSystem &realFileSystem()
{
    static RealFileSystem fs;
    return fs;
}

} // namespace drift::zipstore
