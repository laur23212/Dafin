#pragma once

#include "core/project/clip/Clip.h"
#include "core/base/Time.h"

#include <QHash>
#include <QList>
#include <QLockFile>
#include <QMutex>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

namespace drift {

// Registry of pre-rendered reversed copies of source ranges, so a reversed clip can be read
// forwards instead of asking the decoder for an ever-earlier timestamp (which costs a keyframe
// seek and a GOP re-decode per displayed frame).
//
// This is deliberately a pure cache and lives entirely outside drift::Project: nothing here is
// serialized, nothing enters the undo stack, and nothing is embedded in a .drift bundle. A miss
// is not an error — the caller falls back to decoding the source live, which is what the app did
// before proxies existed, only slower.
class ReverseProxyCache
{
public:
    static ReverseProxyCache &instance();

    // Path of a proxy whose covered source range contains [srcIn, srcOut], or empty when nothing
    // covers it. Sidecar reversed renders are tried before the cache index. *coverEndUs receives the covered range's end — the pivot for the timestamp flip,
    // so proxyUs == coverEndUs - sourceUs.
    QString lookup(const QString &sourcePath, TimeUs srcIn, TimeUs srcOut, TimeUs *coverEndUs) const;
    void insert(const QString &sourcePath, TimeUs coverInUs, TimeUs coverOutUs,
                const QString &proxyPath);

    // Preview proxies: whole-file, low-res copies that keep the source's own timestamps. Only
    // live preview reads them; export always decodes the original. Keyed on the proxy's short
    // side too, so changing the proxy-size setting makes old proxies stop matching.
    //
    // lookupPreview runs for every video clip on every composited frame, so unlike lookup() it
    // does not stat the source — staleness is settled by load() and insertPreview().
    QString lookupPreview(const QString &sourcePath, int shortSide) const;
    void insertPreview(const QString &sourcePath, int shortSide, const QString &proxyPath);
    void removePreview(const QString &sourcePath);

    // Proxies that sit next to the source (Drift-generated or made elsewhere and linked by name).
    // The registry is in-memory only: never written to index.json, never swept, and nothing here
    // deletes a file. lookupPreview prefers these over cache entries.
    struct Sidecars
    {
        QHash<int, QString> generated; // short side -> path
        QString external;              // any resolution

        // Reversed renders named <stem>_reversed_<inMs>-<outMs>.mp4. lookup() reads these
        // without touching the disk; refreshSidecars has already dropped files older than the
        // source.
        struct Reversed
        {
            TimeUs inUs = 0;
            TimeUs outUs = 0;
            QString path;

            bool operator==(const Reversed &) const = default;
        };
        QList<Reversed> reversed;

        bool isEmpty() const { return generated.isEmpty() && external.isEmpty() && reversed.isEmpty(); }
        bool operator==(const Sidecars &) const = default;
    };
    // An empty set erases the entry.
    void setSidecars(const QString &sourcePath, const Sidecars &sidecars);
    // Edits one source's set under the mutex, so proxies and reversed renders updating the same
    // source can't overwrite each other's field. Returns whether anything changed.
    bool updateSidecars(const QString &sourcePath, const std::function<void(Sidecars &)> &edit);
    // Registers a finished sidecar reversed render and deletes the older ones it fully covers.
    void addReversedSidecar(const QString &sourcePath, TimeUs coverInUs, TimeUs coverOutUs,
                            const QString &path);
    void clearSidecars();
    Sidecars sidecars(const QString &sourcePath) const;

    // Set from QSettings by PlaybackEngine; read on the compositor threads.
    static std::atomic<bool> previewProxiesEnabled;
    static std::atomic<int> previewProxyShortSide;
    // Dafin: the open project's "Use proxies in this project" switch (DafinProxyController).
    // Preview reads a proxy only when this and previewProxiesEnabled are both on.
    static std::atomic<bool> projectProxiesEnabled;

    // Dafin "Clear proxy cache": forgets and deletes every preview proxy in the cache folder.
    // Returns how many were removed. Reversed renders and proxies beside the media stay.
    int clearPreviews();
    // Dafin cache cap at runtime: deletes the oldest cached proxies (preview and reversed) until
    // the tracked files fit in maxBytes. The newest one always stays. Unlike sweep() it leaves
    // .part files alone, so a render in progress is safe.
    void trimToSize(qint64 maxBytes);

    // Dafin: proxies last one session. The editor (and the headless app) calls beginSession() after
    // load() and endSession() on quit. Each deletes every render in the cache folder, unless
    // another running Dafin shares it; the one at start-up catches what a crash left behind.
    // Files beside the media are never touched. Both return true when the folder was emptied.
    bool beginSession();
    bool endSession();

    // Dafin: the media that had a preview proxy when a session's cache was emptied, so opening a
    // project can make those proxies again. removePreview() and clearPreviews() forget them.
    static QStringList rememberedPreviews();

    // Reads the on-disk index, dropping entries whose proxy or source is gone or whose source has
    // changed since the render.
    void load();
    // Startup GC: removes stray .part files, then prunes the directory to maxBytes, oldest first.
    // Deleting a proxy that is still referenced is safe; the clip falls back to live decode.
    void sweep(qint64 maxBytes);

#ifdef Q_OS_ANDROID
    // A phone's internal storage is shared with every other app and the user has no file manager
    // route to these proxies, so the budget is a small fraction of the desktop one.
    static constexpr qint64 kDefaultMaxBytes = 1LL * 1024 * 1024 * 1024;
#else
    static constexpr qint64 kDefaultMaxBytes = 8LL * 1024 * 1024 * 1024;
#endif

private:
    ReverseProxyCache() = default;

    struct Entry
    {
        QString proxyPath;
        bool preview = false;
        int shortSide = 0;
        TimeUs coverInUs = 0;
        TimeUs coverOutUs = 0;
        // The source as it was when the render ran. There is no file watching anywhere in the app
        // and ClipReader::open matches on path identity alone, so a source replaced in place has
        // to invalidate by key rather than by path.
        qint64 sourceMtimeMs = 0;
        qint64 sourceSize = 0;
    };

    void saveLocked() const;
    void purgeCacheFolder();

    std::unique_ptr<QLockFile> m_sessionLock; // Dafin: held while this process uses the cache

    mutable QMutex m_mutex;
    QHash<QString, QList<Entry>> m_entries; // absolute source path -> proxies covering parts of it
    QHash<QString, Sidecars> m_sidecars;    // absolute source path -> proxies beside it
};

// Where a clip's video pixels for `timelineUs` actually come from: the reversed proxy when one
// covers the clip, otherwise the source itself. Mattes, face tracks and audio are indexed in the
// source's own time base and must keep using Clip::timelineToSourceUs directly.
struct VideoRead
{
    QString path;
    TimeUs sourceUs = 0;
    // The clip's trim, expressed in the timestamps of `path` — which is not the clip's
    // [srcIn, srcOut] when a reverse proxy is in play, because that file holds the covered range
    // flipped end for end. Whoever needs a *neighbouring* frame rather than this one needs this
    // window to know which neighbours belong to the clip: proxies are matched by containment, so
    // the file routinely holds footage either side of the trim, and on a cut that footage is the
    // next or previous shot.
    //
    // Reading one frame at `sourceUs` never needed this, which is why it is new.
    TimeUs trimLoUs = 0;
    TimeUs trimHiUs = 0;
};
//
// allowPreviewProxy is set only by live preview; export must leave it off so it always reads
// full-quality pixels.
VideoRead resolveVideoRead(const Clip &clip, TimeUs timelineUs, bool allowPreviewProxy = false);

// The path a reversed clip reads its video from, without resolving a time. For retaining decoder
// workers, where tearing down the proxy's worker would reopen the file every frame.
QString videoReadPath(const Clip &clip, bool allowPreviewProxy = false);

// <AppDataLocation>/reversed, created on demand. Mirrors matteCacheDir(). On Android it is
// <CacheLocation>/reversed instead — see the definition.
QString reverseCacheDir();
// A fresh, unused absolute path inside reverseCacheDir(). Never reuse a path: a ClipReader worker
// may already hold the old one open and would keep serving frames from the stale file.
QString newReversePath();

} // namespace drift
