// Dafin: the ZIP store (src/core/base/zip/ZipStore.*) — reading, zip64, safe rewrite, and the
// incremental append with its crash recovery.
//
// No Qt: plain C++ and zlib, so the proof runs anywhere. The heart of it is crashMatrix*: a file
// system kept in memory that can die at any single write, sync, create, rename or remove the save
// makes, and then "lose power" in every way the operating system is allowed to (unflushed data
// kept, dropped, zero-filled or half kept; unflushed directory changes undone). After each crash
// the archive is recovered and must be exactly the old archive or exactly the new one, with every
// entry's checksum verifying. See docs/zip-projects.md.

#include "core/base/zip/ZipStore.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

using namespace drift::zipstore;
namespace fs = std::filesystem;

namespace {

int g_failures = 0;
int g_checks = 0;
std::string g_test;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(cond)) {                                                                             \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_test.c_str(), #cond); \
        }                                                                                          \
    } while (0)

#define CHECK_MSG(cond, msg)                                                                       \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(cond)) {                                                                             \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d [%s] %s — %s\n", __FILE__, __LINE__, g_test.c_str(), \
                         #cond, std::string(msg).c_str());                                         \
        }                                                                                          \
    } while (0)

std::string randomBytes(std::size_t n, unsigned seed)
{
    std::mt19937 rng(seed);
    std::string s(n, '\0');
    for (char &c : s)
        c = char(rng() & 0xff);
    return s;
}

// ── A file system in memory that can crash and lose power ───────────────────────────────────

struct Inode
{
    std::string data;
    std::string synced;
    // Writes since the last sync, oldest first, to replay a subset after a power loss.
    struct Write
    {
        std::uint64_t offset;
        std::string bytes;
    };
    std::vector<Write> pending;
    std::uint64_t truncatedTo = UINT64_MAX; // a truncate since the last sync
};

class MemFs final : public FileSystem
{
public:
    std::map<std::string, std::shared_ptr<Inode>> names;   // what the running process sees
    std::map<std::string, std::shared_ptr<Inode>> durable; // what a power loss keeps
    long ops = 0;
    long crashAt = -1;
    bool dead = false;

    static std::string key(const Path &p) { return p.lexically_normal().generic_string(); }

    // One mutating operation. False once the process has "died".
    bool step(bool *tornHere = nullptr)
    {
        if (dead)
            return false;
        if (crashAt >= 0 && ops++ == crashAt) {
            dead = true;
            if (tornHere)
                *tornHere = true;
            return false;
        }
        if (crashAt < 0)
            ++ops;
        return true;
    }

    void putFile(const Path &p, const std::string &bytes)
    {
        auto node = std::make_shared<Inode>();
        node->data = node->synced = bytes;
        names[key(p)] = node;
        durable[key(p)] = node;
    }

    std::string bytes(const Path &p) const
    {
        auto it = names.find(key(p));
        return it == names.end() ? std::string() : it->second->data;
    }
    bool has(const Path &p) const { return names.count(key(p)) != 0; }

    std::unique_ptr<FileHandle> open(const Path &path, OpenMode mode, std::string *error) override;
    bool exists(const Path &path) override { return names.count(key(path)) != 0; }
    bool remove(const Path &path) override
    {
        if (!step())
            return false;
        return names.erase(key(path)) != 0;
    }
    bool rename(const Path &from, const Path &to) override
    {
        if (!step())
            return false;
        auto it = names.find(key(from));
        if (it == names.end())
            return false;
        auto node = it->second;
        names.erase(it);
        names[key(to)] = node;
        return true;
    }
    bool syncDirectory(const Path &) override
    {
        if (!step())
            return false;
        durable = names;
        return true;
    }

    // Every state a power loss right now may leave. A process crash is the first one.
    std::vector<std::unique_ptr<MemFs>> aftermaths() const
    {
        std::vector<std::unique_ptr<MemFs>> out;
        out.push_back(snapshot(names, [](const Inode &n) { return n.data; }));

        // Distinct inodes in the durable view with unflushed changes; each gets each content
        // variant independently (a clean inode reads the same in all of them).
        std::vector<std::shared_ptr<Inode>> nodes;
        for (const auto &[name, node] : durable) {
            const bool dirty = !node->pending.empty() || node->truncatedTo != UINT64_MAX
                               || node->data != node->synced;
            if (dirty && std::find(nodes.begin(), nodes.end(), node) == nodes.end())
                nodes.push_back(node);
        }
        constexpr int kVariants = 5;
        long combos = 1;
        for (std::size_t i = 0; i < nodes.size(); ++i)
            combos *= kVariants;
        for (long c = 0; c < combos; ++c) {
            std::map<const Inode *, int> choice;
            long rest = c;
            for (const auto &node : nodes) {
                choice[node.get()] = int(rest % kVariants);
                rest /= kVariants;
            }
            out.push_back(snapshot(durable, [&](const Inode &n) {
                const auto it = choice.find(&n);
                return it == choice.end() ? n.data : variant(n, it->second);
            }));
        }
        return out;
    }

private:
    template <typename ContentFn>
    std::unique_ptr<MemFs> snapshot(const std::map<std::string, std::shared_ptr<Inode>> &view,
                                    ContentFn content) const
    {
        auto fs = std::make_unique<MemFs>();
        std::map<const Inode *, std::shared_ptr<Inode>> copies;
        for (const auto &[name, node] : view) {
            auto &copy = copies[node.get()];
            if (!copy) {
                copy = std::make_shared<Inode>();
                copy->data = copy->synced = content(*node);
            }
            fs->names[name] = copy;
        }
        fs->durable = fs->names;
        return fs;
    }

    static void apply(std::string &data, const Inode::Write &w)
    {
        if (data.size() < w.offset + w.bytes.size())
            data.resize(std::size_t(w.offset + w.bytes.size()), '\0');
        std::memcpy(data.data() + w.offset, w.bytes.data(), w.bytes.size());
    }

    static std::string variant(const Inode &n, int which)
    {
        switch (which) {
        case 0: // everything written reached the disk
            return n.data;
        case 1: // nothing since the last sync did
            return n.synced;
        case 2: { // the size grew, the data did not (zeros)
            std::string s = n.synced;
            s.resize(std::max(s.size(), n.data.size()), '\0');
            if (n.data.size() < s.size())
                s.resize(n.data.size());
            return s;
        }
        case 3: { // the first half of the writes made it
            std::string s = n.synced;
            if (n.truncatedTo != UINT64_MAX)
                s.resize(std::size_t(n.truncatedTo));
            for (std::size_t i = 0; i < n.pending.size() / 2; ++i)
                apply(s, n.pending[i]);
            return s;
        }
        default: { // every other write made it, out of order
            std::string s = n.synced;
            for (std::size_t i = 1; i < n.pending.size(); i += 2)
                apply(s, n.pending[i]);
            return s;
        }
        }
    }
};

class MemHandle final : public FileHandle
{
public:
    MemHandle(MemFs *fs, std::shared_ptr<Inode> node, bool writable)
        : m_fs(fs), m_node(std::move(node)), m_writable(writable)
    {
    }

    bool readAt(std::uint64_t offset, void *data, std::size_t size) override
    {
        if (m_fs->dead || offset + size > m_node->data.size())
            return false;
        std::memcpy(data, m_node->data.data() + offset, size);
        return true;
    }
    bool writeAt(std::uint64_t offset, const void *data, std::size_t size) override
    {
        if (!m_writable)
            return false;
        bool torn = false;
        if (!m_fs->step(&torn)) {
            if (torn && size > 1) // died half way through this write
                put(offset, data, size / 2);
            return false;
        }
        put(offset, data, size);
        return true;
    }
    bool sync() override
    {
        if (!m_fs->step())
            return false;
        m_node->synced = m_node->data;
        m_node->pending.clear();
        m_node->truncatedTo = UINT64_MAX;
        return true;
    }
    bool truncate(std::uint64_t size) override
    {
        if (!m_writable || !m_fs->step())
            return false;
        m_node->data.resize(std::size_t(size));
        m_node->truncatedTo = size;
        m_node->pending.clear(); // writes past the new end are gone either way
        return true;
    }
    std::optional<std::uint64_t> size() override { return m_node->data.size(); }
    int linkCount() override
    {
        int n = 0;
        for (const auto &[name, node] : m_fs->names)
            n += node == m_node;
        return std::max(1, n);
    }

private:
    void put(std::uint64_t offset, const void *data, std::size_t size)
    {
        Inode::Write w{offset, std::string(static_cast<const char *>(data), size)};
        std::string &d = m_node->data;
        if (d.size() < offset + size)
            d.resize(std::size_t(offset + size), '\0');
        std::memcpy(d.data() + offset, data, size);
        m_node->pending.push_back(std::move(w));
    }

    MemFs *m_fs;
    std::shared_ptr<Inode> m_node;
    bool m_writable;
};

std::unique_ptr<FileHandle> MemFs::open(const Path &path, OpenMode mode, std::string *error)
{
    const std::string k = key(path);
    auto it = names.find(k);
    switch (mode) {
    case OpenMode::Read:
    case OpenMode::ReadWrite:
        if (it == names.end() || dead) {
            if (error)
                *error = "no such file " + k;
            return nullptr;
        }
        return std::make_unique<MemHandle>(this, it->second, mode == OpenMode::ReadWrite);
    case OpenMode::CreateNew:
        if (it != names.end()) {
            if (error)
                *error = "exists " + k;
            return nullptr;
        }
        [[fallthrough]];
    case OpenMode::CreateReplace: {
        if (!step()) {
            if (error)
                *error = "crashed";
            return nullptr;
        }
        auto node = std::make_shared<Inode>();
        names[k] = node;
        return std::make_unique<MemHandle>(this, node, true);
    }
    }
    return nullptr;
}

// ── Helpers ─────────────────────────────────────────────────────────────────────────────────

using Contents = std::map<std::string, std::string>;

// Reads every entry; nullopt if anything at all is wrong.
std::optional<Contents> readAll(FileSystem &fsys, const Path &archive, std::string *why = nullptr)
{
    std::string error;
    auto file = fsys.open(archive, OpenMode::Read, &error);
    if (!file) {
        if (why)
            *why = error;
        return std::nullopt;
    }
    auto dir = readDirectory(*file, &error);
    if (!dir) {
        if (why)
            *why = error;
        return std::nullopt;
    }
    Contents out;
    for (const Entry &e : dir->entries) {
        auto data = readEntryToMemory(*file, *dir, e, 1ull << 30, &error);
        if (!data || out.count(e.name)) {
            if (why)
                *why = data ? "duplicate " + e.name : error;
            return std::nullopt;
        }
        out[e.name] = *data;
    }
    return out;
}

const Path kArchive = "/proj/show.zip";
const Path kMediaA = "/src/a.bin";
const Path kMediaC = "/src/c.bin";

struct Scenario
{
    MemFs base;
    std::string oldBytes;
    Contents oldContents;
    Contents newContents;
    AppendRequest request;
};

Scenario makeScenario()
{
    Scenario s;
    const std::string a = randomBytes(300 * 1024, 1);
    const std::string c = randomBytes(2 * 1024 * 1024 + 4321, 2); // three 1 MiB chunks
    s.base.putFile(kMediaA, a);
    s.base.putFile(kMediaC, c);
    const std::string manifest1 = std::string(5000, 'x') + "{\"v\":1}";
    const std::string manifest2 = std::string(7000, 'y') + "{\"v\":2}";
    std::vector<NewEntry> initial = {
        NewEntry::fromFile("media/a.bin", kMediaA),
        NewEntry::fromBytes("dafin/project.json", manifest1, true),
        NewEntry::fromBytes("notes/b.txt", "hello", false),
    };
    std::string error;
    const bool written = writeArchiveAtomically(kArchive, initial, nullptr, {}, &error, s.base);
    CHECK_MSG(written, error);
    s.oldBytes = s.base.bytes(kArchive);
    s.oldContents = {{"media/a.bin", a}, {"dafin/project.json", manifest1}, {"notes/b.txt", "hello"}};
    s.newContents = {{"media/a.bin", a}, {"dafin/project.json", manifest2}, {"media/c.bin", c}};
    s.request.add = {NewEntry::fromFile("media/c.bin", kMediaC),
                     NewEntry::fromBytes("dafin/project.json", manifest2, true)};
    s.request.remove = {"notes/b.txt"};
    // Everything above is on "disk" for good.
    for (auto &[name, node] : s.base.names) {
        node->synced = node->data;
        node->pending.clear();
    }
    s.base.durable = s.base.names;
    return s;
}

std::unique_ptr<MemFs> clone(const MemFs &from)
{
    auto fs = std::make_unique<MemFs>();
    std::map<const Inode *, std::shared_ptr<Inode>> copies;
    for (const auto &[name, node] : from.names) {
        auto &copy = copies[node.get()];
        if (!copy)
            copy = std::make_shared<Inode>(*node);
        fs->names[name] = copy;
    }
    for (const auto &[name, node] : from.durable)
        fs->durable[name] = copies.count(node.get()) ? copies[node.get()] : std::make_shared<Inode>(*node);
    return fs;
}

// ── Tests ───────────────────────────────────────────────────────────────────────────────────

void safeNames()
{
    g_test = "safeNames";
    CHECK(isSafeName("media/clip.mp4"));
    CHECK(isSafeName("folder/"));
    CHECK(isSafeName("a/b/c.txt"));
    CHECK(isSafeName("ünïcødé/片.png"));
    CHECK(!isSafeName(""));
    CHECK(!isSafeName("/etc/passwd"));
    CHECK(!isSafeName("../x"));
    CHECK(!isSafeName("a/../../x"));
    CHECK(!isSafeName("a/./x"));
    CHECK(!isSafeName("C:/x"));
    CHECK(!isSafeName("a\\b"));
    CHECK(!isSafeName("a//b"));
    CHECK(!isSafeName(std::string("a\0b", 3)));
}

void roundTrip(bool zip64)
{
    g_test = zip64 ? "roundTrip(zip64)" : "roundTrip";
    testing::setForceZip64(zip64);
    MemFs mem;
    mem.putFile("/m/v.mp4", randomBytes(1500000, 3));
    std::vector<NewEntry> entries = {
        NewEntry::fromFile("media/v.mp4", "/m/v.mp4"),
        NewEntry::fromBytes("dafin/project.json", std::string(100000, 'a'), true),
        NewEntry::fromBytes("empty.txt", "", false),
        NewEntry::fromBytes("empty-deflated.txt", "", true),
        NewEntry::fromBytes("dir/", "", false),
    };
    std::string error;
    CHECK_MSG(writeArchiveAtomically("/out.zip", entries, nullptr, {}, &error, mem), error);
    auto all = readAll(mem, "/out.zip", &error);
    CHECK_MSG(all.has_value(), error);
    if (all) {
        CHECK(all->size() == 5);
        CHECK((*all)["media/v.mp4"] == mem.bytes("/m/v.mp4"));
        CHECK((*all)["dafin/project.json"] == std::string(100000, 'a'));
        CHECK((*all)["empty.txt"].empty());
    }
    auto file = mem.open("/out.zip", OpenMode::Read, &error);
    auto dir = readDirectory(*file, &error);
    CHECK(dir && dir->zip64 == zip64);
    if (dir) {
        const Entry *json = dir->find("dafin/project.json");
        CHECK(json && json->method == kMethodDeflate && json->compressedSize < 2000);
        const Entry *video = dir->find("media/v.mp4");
        CHECK(video && video->method == kMethodStored);
        // A stored entry is its bytes in place: a player can read it without extracting.
        auto range = storedRange(*file, *dir, *video, &error);
        CHECK(range && range->size == 1500000);
        if (range)
            CHECK(mem.bytes("/out.zip").substr(std::size_t(range->offset), 1500000) == mem.bytes("/m/v.mp4"));
        CHECK(!storedRange(*file, *dir, *json, &error));
        CHECK(verifyAll(*file, *dir, {}, &error));
        CHECK(dir->deadBytes() <= 20 * dir->entries.size()); // zip64 local extras are not counted
    }

    // Rewrite carrying entries over raw, renaming one, adding one, dropping one.
    std::vector<NewEntry> next = {NewEntry::fromExisting(*dir->find("media/v.mp4")),
                                  NewEntry::fromExisting(*dir->find("dafin/project.json"), "dafin/old.json"),
                                  NewEntry::fromBytes("new.txt", "new", false)};
    const Path from = "/out.zip";
    CHECK_MSG(writeArchiveAtomically("/out.zip", next, &from, {}, &error, mem), error);
    all = readAll(mem, "/out.zip", &error);
    CHECK_MSG(all.has_value(), error);
    if (all) {
        CHECK(all->size() == 3);
        CHECK((*all)["dafin/old.json"] == std::string(100000, 'a'));
        CHECK((*all)["media/v.mp4"] == mem.bytes("/m/v.mp4"));
    }
    // No temporary file left behind.
    for (const auto &[name, node] : mem.names)
        CHECK_MSG(name.find(".dafin-tmp-") == std::string::npos, name);
    testing::setForceZip64(false);
}

void manyEntriesNeedZip64()
{
    g_test = "manyEntriesNeedZip64";
    MemFs mem;
    std::vector<NewEntry> entries;
    for (int i = 0; i < 70000; ++i)
        entries.push_back(NewEntry::fromBytes("s/" + std::to_string(i), std::to_string(i * 7), false));
    std::string error;
    CHECK_MSG(writeArchiveAtomically("/many.zip", entries, nullptr, {}, &error, mem), error);
    auto dir = readDirectory("/many.zip", &error, mem);
    CHECK_MSG(dir.has_value(), error);
    if (dir) {
        CHECK(dir->zip64);
        CHECK(dir->entries.size() == 70000);
        auto file = mem.open("/many.zip", OpenMode::Read, &error);
        auto v = readEntryToMemory(*file, *dir, *dir->find("s/69999"), 100, &error);
        CHECK(v && *v == std::to_string(69999 * 7));
    }
}

void corruptionIsCaught()
{
    g_test = "corruptionIsCaught";
    MemFs mem;
    mem.putFile("/m", randomBytes(50000, 9));
    std::string error;
    CHECK(writeArchiveAtomically("/c.zip", {NewEntry::fromFile("m", "/m"),
                                            NewEntry::fromBytes("t", std::string(9000, 'q'), true)},
                                 nullptr, {}, &error, mem));
    const std::string good = mem.bytes("/c.zip");
    // Flip one byte inside each entry's data in turn: every flip is reported, none crashes.
    for (std::size_t at : {std::size_t(100), std::size_t(30000), good.size() - 200}) {
        std::string bad = good;
        bad[at] = char(bad[at] ^ 0x5a);
        mem.putFile("/bad.zip", bad);
        auto file = mem.open("/bad.zip", OpenMode::Read, &error);
        auto dir = readDirectory(*file, &error);
        const bool verified = dir && verifyAll(*file, *dir, {}, &error);
        CHECK_MSG(!verified, "flip at " + std::to_string(at) + " was not noticed");
    }
}

void garbageNeverCrashes()
{
    g_test = "garbageNeverCrashes";
    MemFs mem;
    mem.putFile("/m", randomBytes(20000, 4));
    std::string error;
    testing::setForceZip64(true);
    CHECK(writeArchiveAtomically("/g.zip", {NewEntry::fromFile("m", "/m"),
                                            NewEntry::fromBytes("t", std::string(5000, 'z'), true),
                                            NewEntry::fromBytes("u", "u", false)},
                                 nullptr, {}, &error, mem));
    testing::setForceZip64(false);
    const std::string good = mem.bytes("/g.zip");
    std::mt19937 rng(77);
    int rejected = 0;
    for (int round = 0; round < 4000; ++round) {
        std::string bad = good;
        const int flips = 1 + int(rng() % 4);
        for (int f = 0; f < flips; ++f) {
            // Mostly the headers and the directory, where the parser's bounds live.
            const std::size_t at = rng() % 3 ? good.size() - 1 - (rng() % std::min<std::size_t>(good.size(), 400))
                                             : rng() % good.size();
            bad[at] = char(rng());
        }
        if (rng() % 10 == 0)
            bad.resize(rng() % bad.size());
        mem.putFile("/bad.zip", bad);
        auto file = mem.open("/bad.zip", OpenMode::Read, &error);
        auto dir = readDirectory(*file, &error);
        if (!dir || !verifyAll(*file, *dir, {}, &error))
            ++rejected;
    }
    CHECK(rejected > 1000);
}

// The append, done to completion: new set present, old bytes untouched as a prefix.
void appendWorks()
{
    g_test = "appendWorks";
    Scenario s = makeScenario();
    std::string error;
    const AppendStatus status = appendEntries(kArchive, s.request, {}, &error, s.base);
    CHECK_MSG(status == AppendStatus::Appended, error);
    const std::string now = s.base.bytes(kArchive);
    CHECK(now.size() > s.oldBytes.size());
    CHECK(now.compare(0, s.oldBytes.size(), s.oldBytes) == 0);
    auto all = readAll(s.base, kArchive, &error);
    CHECK_MSG(all && *all == s.newContents, error);
    CHECK(!s.base.has(journalPathFor(kArchive)));
    auto dir = readDirectory(kArchive, &error, s.base);
    CHECK(dir && dir->deadBytes() > 0); // the old directory and the replaced manifest
    // Appending again on top works too.
    AppendRequest more;
    more.add = {NewEntry::fromBytes("stickers/pack.json", "{}", true)};
    CHECK(appendEntries(kArchive, more, {}, &error, s.base) == AppendStatus::Appended);
    all = readAll(s.base, kArchive, &error);
    CHECK(all && all->size() == 4 && (*all)["stickers/pack.json"] == "{}");
}

void appendCancelRestoresBytes()
{
    g_test = "appendCancelRestoresBytes";
    Scenario s = makeScenario();
    std::string error;
    int calls = 0;
    const AppendStatus status = appendEntries(kArchive, s.request,
                                              [&](std::uint64_t, std::uint64_t) { return ++calls < 2; },
                                              &error, s.base);
    CHECK(status == AppendStatus::Cancelled);
    CHECK(s.base.bytes(kArchive) == s.oldBytes);
    CHECK(!s.base.has(journalPathFor(kArchive)));
}

void hardLinkedArchiveIsNotAppended()
{
    g_test = "hardLinkedArchiveIsNotAppended";
    Scenario s = makeScenario();
    s.base.names[MemFs::key("/proj/backups/show-1.zip")] = s.base.names[MemFs::key(kArchive)];
    std::string error;
    CHECK(appendEntries(kArchive, s.request, {}, &error, s.base) == AppendStatus::NeedsRewrite);
    CHECK(s.base.bytes(kArchive) == s.oldBytes);
    CHECK(!s.base.has(journalPathFor(kArchive)));
}

void recoveryLeavesForeignFilesAlone()
{
    g_test = "recoveryLeavesForeignFilesAlone";
    // A journal from an interrupted append, then the archive replaced by another file entirely.
    Scenario s = makeScenario();
    s.base.ops = 0;
    s.base.crashAt = 3; // after the journal is durable, during the first entry
    std::string error;
    appendEntries(kArchive, s.request, {}, &error, s.base);
    auto after = clone(s.base);
    after->dead = false;
    after->crashAt = -1;
    const std::string other = randomBytes(s.oldBytes.size() + 5000, 99);
    after->names[MemFs::key(kArchive)]->data = other;
    CHECK(after->has(journalPathFor(kArchive)));
    CHECK(recoverInterruptedAppend(kArchive, &error, *after) == RecoveryStatus::Failed);
    CHECK(after->bytes(kArchive) == other); // not truncated
    CHECK(after->has(journalPathFor(kArchive)));

    // A torn journal means the append never began writing: removed, archive untouched.
    MemFs torn = std::move(*clone(makeScenario().base));
    torn.putFile(journalPathFor(kArchive), "DAFINZJ1\x01\x02");
    const std::string before = torn.bytes(kArchive);
    CHECK(recoverInterruptedAppend(kArchive, &error, torn) == RecoveryStatus::StaleJournal);
    CHECK(torn.bytes(kArchive) == before);
    CHECK(!torn.has(journalPathFor(kArchive)));
}

// Every crash point × every power-loss outcome → old archive or new archive, nothing else.
void crashMatrixAppend(bool zip64)
{
    g_test = zip64 ? "crashMatrixAppend(zip64)" : "crashMatrixAppend";
    testing::setForceZip64(zip64);
    Scenario s = makeScenario();
    std::string error;

    long totalOps = 0;
    {
        auto fs = clone(s.base);
        fs->ops = 0;
        CHECK(appendEntries(kArchive, s.request, {}, &error, *fs) == AppendStatus::Appended);
        totalOps = fs->ops;
    }
    CHECK(totalOps > 8);

    long cases = 0, sawOld = 0, sawNew = 0;
    for (long k = 0; k <= totalOps; ++k) {
        auto fs = clone(s.base);
        fs->ops = 0;
        fs->crashAt = k;
        appendEntries(kArchive, s.request, {}, &error, *fs);
        for (auto &after : fs->aftermaths()) {
            ++cases;
            std::string why;
            const RecoveryStatus status = recoverInterruptedAppend(kArchive, &why, *after);
            CHECK_MSG(status != RecoveryStatus::Failed, "crash at op " + std::to_string(k) + ": " + why);
            CHECK_MSG(!after->has(journalPathFor(kArchive)), "journal left, op " + std::to_string(k));
            const std::string bytes = after->bytes(kArchive);
            if (bytes == s.oldBytes) {
                ++sawOld;
            } else {
                auto all = readAll(*after, kArchive, &why);
                const bool isNew = all && *all == s.newContents;
                CHECK_MSG(isNew, "crash at op " + std::to_string(k) + " left neither archive: " + why);
                sawNew += isNew;
            }
            // And the recovered archive takes the next append.
            if (cases % 7 == 0) {
                AppendRequest again;
                again.add = {NewEntry::fromBytes("again.txt", "again", false)};
                CHECK(appendEntries(kArchive, again, {}, &why, *after) == AppendStatus::Appended);
                auto all = readAll(*after, kArchive, &why);
                CHECK_MSG(all && (*all)["again.txt"] == "again", why);
            }
        }
    }
    CHECK(sawOld > 0 && sawNew > 0);
    std::printf("  %s: %ld crash points, %ld outcomes (old %ld, new %ld)\n", g_test.c_str(),
                totalOps + 1, cases, sawOld, sawNew);
    testing::setForceZip64(false);
}

// The same for a full rewrite: the target is the old file or the new one.
void crashMatrixRewrite()
{
    g_test = "crashMatrixRewrite";
    Scenario s = makeScenario();
    std::string error;
    auto dir = readDirectory(kArchive, &error, s.base);
    CHECK(dir.has_value());
    if (!dir)
        return;
    const std::vector<NewEntry> entries = {
        NewEntry::fromExisting(*dir->find("media/a.bin")),
        NewEntry::fromFile("media/c.bin", kMediaC),
        NewEntry::fromBytes("dafin/project.json", s.newContents["dafin/project.json"], true),
    };
    long totalOps = 0;
    {
        auto fs = clone(s.base);
        fs->ops = 0;
        CHECK(writeArchiveAtomically(kArchive, entries, &kArchive, {}, &error, *fs));
        totalOps = fs->ops;
    }
    long cases = 0;
    for (long k = 0; k <= totalOps; ++k) {
        auto fs = clone(s.base);
        fs->ops = 0;
        fs->crashAt = k;
        writeArchiveAtomically(kArchive, entries, &kArchive, {}, &error, *fs);
        for (auto &after : fs->aftermaths()) {
            ++cases;
            const std::string bytes = after->bytes(kArchive);
            if (bytes == s.oldBytes)
                continue;
            std::string why;
            auto all = readAll(*after, kArchive, &why);
            CHECK_MSG(all && *all == s.newContents, "rewrite crash at op " + std::to_string(k) + ": " + why);
        }
    }
    std::printf("  %s: %ld crash points, %ld outcomes\n", g_test.c_str(), totalOps + 1, cases);
}

// ── Real files: what other programs make of our archives ────────────────────────────────────

fs::path tempDir()
{
    fs::path dir = fs::temp_directory_path() / ("tst_zipstore-" + std::to_string(std::random_device{}()));
    fs::create_directories(dir);
    return dir;
}

void writeFile(const fs::path &p, const std::string &bytes)
{
    std::ofstream(p, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size()));
}

void realFiles()
{
    g_test = "realFiles";
    const fs::path dir = tempDir();
    const fs::path media = dir / "clip ü.bin";
    writeFile(media, randomBytes(3 * 1024 * 1024 + 17, 5));
    const fs::path archive = dir / "project ü.zip";
    std::string error;
    CHECK_MSG(writeArchiveAtomically(archive, {NewEntry::fromFile("media/clip ü.bin", media),
                                               NewEntry::fromBytes("dafin/project.json", "{\"a\":1}", true)},
                                     nullptr, {}, &error),
              error);
    AppendRequest add;
    add.add = {NewEntry::fromBytes("stickers/s.json", std::string(4000, 's'), true),
               NewEntry::fromBytes("dafin/project.json", "{\"a\":2}", true)};
    CHECK_MSG(appendEntries(archive, add, {}, &error) == AppendStatus::Appended, error);
    auto all = readAll(realFileSystem(), archive, &error);
    CHECK_MSG(all && all->size() == 3 && (*all)["dafin/project.json"] == "{\"a\":2}", error);
    CHECK(!fs::exists(journalPathFor(archive)));

#ifndef _WIN32
    // A hard-linked archive (how backups are made) is never appended to.
    const fs::path link = dir / "backup.zip";
    fs::create_hard_link(archive, link);
    const auto sizeBefore = fs::file_size(archive);
    CHECK(appendEntries(archive, add, {}, &error) == AppendStatus::NeedsRewrite);
    CHECK(fs::file_size(link) == sizeBefore);
    fs::remove(link);
#endif

    // Leave copies for the interoperability check (python zipfile, Info-ZIP unzip) if asked.
    if (const char *dump = std::getenv("ZIPSTORE_DUMP_DIR")) {
        fs::create_directories(dump);
        fs::copy_file(archive, fs::path(dump) / "appended.zip", fs::copy_options::overwrite_existing);
        testing::setForceZip64(true);
        const fs::path z64 = fs::path(dump) / "forced-zip64.zip";
        fs::remove(z64);
        CHECK(writeArchiveAtomically(z64, {NewEntry::fromFile("media/clip.bin", media),
                                           NewEntry::fromBytes("t.json", "{}", true)},
                                     nullptr, {}, &error));
        AppendRequest more;
        more.add = {NewEntry::fromBytes("added.txt", "added", false)};
        CHECK(appendEntries(z64, more, {}, &error) == AppendStatus::Appended);
        testing::setForceZip64(false);
    }

    // Past 4 GiB for real, when there is room and time (ZIPSTORE_BIG=1).
    if (std::getenv("ZIPSTORE_BIG")) {
        const fs::path big = dir / "big.bin";
        {
            std::ofstream out(big, std::ios::binary);
            const std::string block = randomBytes(1 << 20, 6);
            for (int i = 0; i < 4200; ++i) // 4.1 GiB
                out.write(block.data(), std::streamsize(block.size()));
        }
        const fs::path bigZip = dir / "big.zip";
        CHECK_MSG(writeArchiveAtomically(bigZip, {NewEntry::fromBytes("first.txt", "1", false),
                                                  NewEntry::fromFile("big.bin", big)},
                                         nullptr, {}, &error),
                  error);
        fs::remove(big);
        AppendRequest after;
        after.add = {NewEntry::fromBytes("after.txt", "past 4 GiB", false)};
        CHECK_MSG(appendEntries(bigZip, after, {}, &error) == AppendStatus::Appended, error);
        auto d = readDirectory(bigZip, &error);
        CHECK(d && d->zip64 && d->find("after.txt") && d->find("after.txt")->localHeaderOffset > 0xFFFFFFFFull);
        auto f = realFileSystem().open(bigZip, OpenMode::Read, &error);
        CHECK(d && f && verifyAll(*f, *d, {}, &error));
        if (const char *dump = std::getenv("ZIPSTORE_DUMP_DIR"))
            fs::copy_file(bigZip, fs::path(dump) / "big.zip", fs::copy_options::overwrite_existing);
    }
    fs::remove_all(dir);
}

} // namespace

int main()
{
    safeNames();
    roundTrip(false);
    roundTrip(true);
    manyEntriesNeedZip64();
    corruptionIsCaught();
    garbageNeverCrashes();
    appendWorks();
    appendCancelRestoresBytes();
    hardLinkedArchiveIsNotAppended();
    recoveryLeavesForeignFilesAlone();
    crashMatrixAppend(false);
    crashMatrixAppend(true);
    crashMatrixRewrite();
    realFiles();
    std::printf("tst_zipstore: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
