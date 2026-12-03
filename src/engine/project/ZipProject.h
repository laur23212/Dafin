#pragma once

#include "engine/project/ProjectBundle.h"

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

// Dafin: a project kept in an ordinary ZIP archive — the .drift container's manifest and media
// layout, in a file any unzip tool can open, that Dafin opens without the user unpacking it and can
// add to without rewriting it.
//
//   dafin/project.json            the .drift manifest (format, project, addons, media, document),
//                                 deflated; each embedded media entry also names its ZIP entry
//                                 ("entry"), its size and its SHA-256
//   dafin/backups/project-*.json  the five manifests before this one
//   media/<name>                  embedded media, stored uncompressed, so a player can read it in
//                                 place (zipstore::storedRange)
//   anything else                 kept as it is: a ZIP of footage or stickers stays itself
//
// Integrity: every entry has the ZIP's CRC-32, checked on every read; media also has a SHA-256,
// checked when it is unpacked. Saving rewrites the archive atomically (unchanged media copied as
// its stored bytes, never recompressed), or, when WriteOptions::allowAppend is set, appends only
// what is new behind a journal that an interrupted save is rolled back from (docs/zip-projects.md).

namespace drift::zipproject {

inline constexpr char kManifestEntry[] = "dafin/project.json";
inline constexpr char kBackupPrefix[] = "dafin/backups/";
inline constexpr char kMediaPrefix[] = "media/";
inline constexpr int kKeepManifestBackups = 5;

// "PK\3\4" or an empty archive's "PK\5\6".
bool isZipFile(const QString &path);
// A ZIP with dafin/project.json at its root.
bool isZipProject(const QString &path);

// Puts back an archive an interrupted fast save left half written. Readers below call it; it is a
// no-op when there is nothing to recover. False (with `error`) when it cannot be fixed safely.
bool recover(const QString &path, QString *error);

// Same contracts as drift::bundle's.
std::optional<bundle::BundleInfo> readManifest(const QString &path, QString *error);
bool extract(const QString &path, const QString &destDir, const bundle::ProgressFn &progress,
             QHash<QString, QString> *pathRemap, QString *error);

struct WriteOptions
{
    // Where this archive's media was unpacked when it was opened. A file there that is still the
    // archive's own entry is kept rather than written again (only when the archive holds the
    // same project id as the request: a Save As over another project's archive copies everything).
    QString extractionDir;
    // Append instead of rewriting when that is possible (off by default: see docs/zip-projects.md).
    bool allowAppend = false;
    // Whatever is at `path` is being replaced (Save As over another file): nothing of it is kept.
    // Otherwise entries that are not the project's own (the user's files) stay in the archive.
    bool replaceExisting = false;
    // Called once, just before a full rewrite replaces the file (the place to keep a backup of it).
    std::function<void()> beforeRewrite;
};

enum class SaveKind { Rewritten, Appended };

bool write(const QString &path, const bundle::WriteRequest &request, const bundle::ProgressFn &progress,
           QString *error, const WriteOptions &options = {}, SaveKind *kind = nullptr);

// ── Browsing any ZIP ─────────────────────────────────────────────────────────────────────────

struct ArchiveItem
{
    QString name;     // path inside the archive
    QString kind;     // video, audio, image, font, lottie, subtitle, project, other
    quint64 size = 0; // uncompressed
    bool stored = false;   // uncompressed: readable in place
    bool readable = true;  // false for encrypted entries and unknown compression
};

// Files only (no directory entries, nothing under dafin/), in archive order.
QList<ArchiveItem> listArchive(const QString &path, QString *error);
QString kindForName(const QString &name);

// Unpacks the named entries (checked as they land) to destDir/<name>, keeping a copy already there
// at the right size. Returns the paths, in the order asked; empty with `error` on failure.
QStringList extractEntries(const QString &path, const QStringList &names, const QString &destDir,
                           const bundle::ProgressFn &progress, QString *error);

// Small entries straight into memory (thumbnails, previews of stills), up to maxSize.
std::optional<QByteArray> readEntry(const QString &path, const QString &name, qint64 maxSize,
                                    QString *error);

// Adds (or replaces) files in any archive, creating it if needed: each pair is <name inside the
// archive, file on disk>.
bool addFiles(const QString &path, const QList<QPair<QString, QString>> &files, bool allowAppend,
              const bundle::ProgressFn &progress, QString *error, SaveKind *kind = nullptr);

} // namespace drift::zipproject
