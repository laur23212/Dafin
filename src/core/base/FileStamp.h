#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QString>

#include <unordered_map>

// Dafin: what a file stat said about a path, kept for a second. The compositor asked the file
// system about every still image, looping mask and image parameter on every frame; on a hard disk,
// a USB stick, a network folder or under an antivirus scan each frame waited on those stats.
//
// A file rewritten in place is noticed within kTtlMs. Code that rewrites media it knows about
// calls forget() so the next frame sees it at once (AppController::forgetChangedMediaSource).
// Header-only so any layer can use it; thread-safe (preview and export compositors share it).
namespace drift::filestamp {

inline constexpr qint64 kTtlMs = 1000;
// More paths than any project uses; past it the map is simply emptied.
inline constexpr size_t kMaxEntries = 4096;

struct Stamp
{
    bool exists = false;
    bool isFile = false;
    qint64 modifiedMs = 0;
    qint64 size = 0;

    bool operator==(const Stamp &) const = default;
};

namespace detail {
struct Entry
{
    qint64 checkedAtMs = 0;
    Stamp stamp;
};

struct Cache
{
    QMutex mutex;
    std::unordered_map<QString, Entry> entries;
};

inline Cache &cache()
{
    static Cache instance;
    return instance;
}

inline qint64 nowMs()
{
    static const QElapsedTimer monotonic = [] {
        QElapsedTimer timer;
        timer.start();
        return timer;
    }();
    return monotonic.elapsed();
}

inline Stamp statNow(const QString &path)
{
    Stamp stamp;
    const QFileInfo info(path);
    stamp.exists = info.exists();
    if (stamp.exists) {
        stamp.isFile = info.isFile();
        stamp.modifiedMs = info.lastModified().toMSecsSinceEpoch();
        stamp.size = info.size();
    }
    return stamp;
}
} // namespace detail

// `atMs` is for the tests; everything else uses the monotonic clock.
inline Stamp of(const QString &path, qint64 atMs)
{
    detail::Cache &c = detail::cache();
    {
        QMutexLocker lock(&c.mutex);
        const auto it = c.entries.find(path);
        if (it != c.entries.end() && atMs >= it->second.checkedAtMs
            && atMs - it->second.checkedAtMs < kTtlMs)
            return it->second.stamp;
    }
    // Stat outside the lock: a slow disk must not hold up a compositor reading another path.
    const Stamp stamp = detail::statNow(path);
    QMutexLocker lock(&c.mutex);
    if (c.entries.size() >= kMaxEntries)
        c.entries.clear();
    c.entries[path] = detail::Entry{atMs, stamp};
    return stamp;
}

inline Stamp of(const QString &path)
{
    return of(path, detail::nowMs());
}

inline void forget(const QString &path)
{
    detail::Cache &c = detail::cache();
    QMutexLocker lock(&c.mutex);
    c.entries.erase(path);
}

inline void forgetAll()
{
    detail::Cache &c = detail::cache();
    QMutexLocker lock(&c.mutex);
    c.entries.clear();
}

} // namespace drift::filestamp
