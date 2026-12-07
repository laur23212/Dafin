#include "engine/project/ZipProject.h"

#include "core/base/zip/ZipStore.h"
#include "core/project/media/ImageSequence.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QTimeZone>

#include <algorithm>
#include <memory>

namespace drift::zipproject {
namespace zs = drift::zipstore;
namespace {

constexpr int kContainerVersion = 1;
// The manifest holds the timeline and its undo history; this is far past any real one.
constexpr quint64 kMaxManifestSize = 1024ull * 1024 * 1024;
// A save that would leave more than this much of the file unused rewrites it instead.
constexpr quint64 kCompactAbove = 256ull * 1024 * 1024;

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

zs::Path toPath(const QString &path)
{
    return zs::Path(path.toStdU16String());
}

std::string utf8(const QString &s)
{
    const QByteArray b = s.toUtf8();
    return std::string(b.constData(), std::size_t(b.size()));
}

QString fromUtf8(const std::string &s)
{
    return QString::fromUtf8(s.data(), qsizetype(s.size()));
}

QString detail(const std::string &error)
{
    return fromUtf8(error);
}

zs::ProgressFn adapt(const bundle::ProgressFn &progress)
{
    if (!progress)
        return {};
    return [progress](std::uint64_t done, std::uint64_t total) {
        return progress(qint64(done), qint64(total));
    };
}

struct Opened
{
    std::unique_ptr<zs::FileHandle> file;
    zs::Directory dir;
};

std::optional<Opened> openArchive(const QString &path, QString *error)
{
    if (!recover(path, error))
        return std::nullopt;
    std::string e;
    Opened opened;
    opened.file = zs::realFileSystem().open(toPath(path), zs::OpenMode::Read, &e);
    if (!opened.file) {
        fail(error, QCoreApplication::translate("ZipProject", "Couldn’t open %1").arg(QFileInfo(path).fileName()));
        return std::nullopt;
    }
    std::optional<zs::Directory> dir = zs::readDirectory(*opened.file, &e);
    if (!dir) {
        fail(error, QCoreApplication::translate("ZipProject", "%1 is not a readable ZIP archive: %2").arg(QFileInfo(path).fileName(), detail(e)));
        return std::nullopt;
    }
    opened.dir = std::move(*dir);
    return opened;
}

// The file behind a media path (an image sequence's first frame), as planLayout reads it.
QString backingPath(const QString &path)
{
    if (const std::optional<ImageSequence> sequence = parseImageSequencePath(path))
        return QFileInfo(imageSequenceFramePath(*sequence, sequence->start)).absoluteFilePath();
    return QFileInfo(path).absoluteFilePath();
}

qint64 modifiedMs(const QString &path)
{
    const QDateTime t = QFileInfo(path).lastModified(QTimeZone::UTC);
    return t.isValid() ? t.toMSecsSinceEpoch() : -1;
}

// An embedded file's place in the archive.
struct MediaRef
{
    QString entry;
    QByteArray sha256; // raw bytes
    quint64 size = 0;
    // The file it was copied from and that file's modification time then (ms since the epoch,
    // -1 unknown): a later save of the same project keeps the entry while both still match.
    QString source;
    qint64 sourceModified = -1;
};

struct ProjectData
{
    bundle::BundleInfo info;
    QHash<QString, MediaRef> refs; // by fileName (where it lands)
    QByteArray manifestJson;
};

std::optional<ProjectData> parseProject(Opened &archive, QString *error)
{
    const zs::Entry *manifest = archive.dir.find(kManifestEntry);
    if (!manifest) {
        fail(error, QCoreApplication::translate("ZipProject", "This ZIP archive is not a Dafin project"));
        return std::nullopt;
    }
    std::string e;
    const std::optional<std::string> bytes =
        zs::readEntryToMemory(*archive.file, archive.dir, *manifest, kMaxManifestSize, &e);
    if (!bytes) {
        fail(error, QCoreApplication::translate("ZipProject", "The project in this ZIP archive is damaged: %1").arg(detail(e)));
        return std::nullopt;
    }

    ProjectData data;
    data.manifestJson = QByteArray(bytes->data(), qsizetype(bytes->size()));
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data.manifestJson, &parseError);
    if (!document.isObject()) {
        fail(error, QCoreApplication::translate("ZipProject", "The project in this ZIP archive is not valid JSON: %1").arg(parseError.errorString()));
        return std::nullopt;
    }
    const QJsonObject root = document.object();
    bundle::BundleInfo &info = data.info;

    const QJsonObject format = root.value(QStringLiteral("format")).toObject();
    info.formatVersion = format.value(QStringLiteral("version")).toString();
    info.appVersion = format.value(QStringLiteral("appVersion")).toString();
    const int major = info.formatVersion.section(QLatin1Char('.'), 0, 0).toInt();
    if (major <= 0) {
        fail(error, QCoreApplication::translate("ZipProject", "The project in this ZIP archive has no format version"));
        return std::nullopt;
    }
    if (major > bundle::kFormatMajor
        || format.value(QStringLiteral("containerVersion")).toInt(1) > kContainerVersion) {
        fail(error, QCoreApplication::translate("ZipProject", "This project was saved by a newer version of Dafin (format %1) — update to open it")
                        .arg(info.formatVersion));
        return std::nullopt;
    }

    const QJsonObject project = root.value(QStringLiteral("project")).toObject();
    info.projectId = project.value(QStringLiteral("id")).toString();
    info.title = project.value(QStringLiteral("title")).toString();
    info.author = project.value(QStringLiteral("author")).toString();
    info.description = project.value(QStringLiteral("description")).toString();
    info.createdAt = QDateTime::fromString(project.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
    info.modifiedAt = QDateTime::fromString(project.value(QStringLiteral("modifiedAt")).toString(), Qt::ISODate);
    if (info.projectId.isEmpty() || info.projectId.contains(QLatin1Char('/'))
        || info.projectId.contains(QLatin1Char('\\')) || info.projectId.contains(QLatin1String(".."))) {
        fail(error, QCoreApplication::translate("ZipProject", "The project in this ZIP archive has no valid id"));
        return std::nullopt;
    }

    for (const QJsonValue &value : root.value(QStringLiteral("addons")).toArray()) {
        const QJsonObject object = value.toObject();
        bundle::AddonRef addon;
        addon.id = object.value(QStringLiteral("id")).toString();
        addon.version = object.value(QStringLiteral("version")).toString();
        addon.name = object.value(QStringLiteral("name")).toString();
        for (const QJsonValue &kind : object.value(QStringLiteral("kinds")).toArray())
            addon.kinds.append(kind.toString());
        info.addons.append(addon);
    }

    QSet<QString> countedEntries;
    for (const QJsonValue &value : root.value(QStringLiteral("media")).toArray()) {
        const QJsonObject object = value.toObject();
        bundle::MediaEntry entry;
        entry.originalPath = object.value(QStringLiteral("originalPath")).toString();
        entry.role = bundle::mediaRoleFromString(object.value(QStringLiteral("role")).toString());
        entry.embedded = object.value(QStringLiteral("storage")).toString() == QLatin1String("embedded");
        entry.resourceOf = object.value(QStringLiteral("resourceOf")).toString();
        if (entry.embedded) {
            entry.fileName = object.value(QStringLiteral("fileName")).toString();
            if (!zs::isSafeName(utf8(entry.fileName)) || entry.fileName.endsWith(QLatin1Char('/'))) {
                fail(error, QCoreApplication::translate("ZipProject", "Unsafe file name in project: %1").arg(entry.fileName));
                return std::nullopt;
            }
            if (!bundle::isSequenceMedia(entry)) {
                MediaRef ref;
                ref.entry = object.value(QStringLiteral("entry")).toString();
                ref.size = quint64(object.value(QStringLiteral("size")).toDouble());
                ref.sha256 = QByteArray::fromHex(object.value(QStringLiteral("sha256")).toString().toLatin1());
                ref.source = backingPath(entry.originalPath);
                ref.sourceModified = qint64(object.value(QStringLiteral("sourceModified")).toDouble(-1));
                const zs::Entry *zipEntry = archive.dir.find(utf8(ref.entry));
                if (!zipEntry || zipEntry->size != ref.size || ref.sha256.size() != 32) {
                    fail(error, QCoreApplication::translate("ZipProject", "The project lists %1, which is missing or damaged in the archive")
                                    .arg(entry.fileName));
                    return std::nullopt;
                }
                const auto known = data.refs.constFind(entry.fileName);
                if (known != data.refs.constEnd() && known->entry != ref.entry) {
                    fail(error, QCoreApplication::translate("ZipProject", "The project lists %1 twice").arg(entry.fileName));
                    return std::nullopt;
                }
                data.refs.insert(entry.fileName, ref);
                entry.blob = int(zipEntry - archive.dir.entries.data());
                if (!countedEntries.contains(ref.entry)) {
                    countedEntries.insert(ref.entry);
                    info.embeddedBytes += ref.size;
                }
            }
        }
        info.media.append(entry);
    }

    info.document = root.value(QStringLiteral("document")).toObject();
    if (info.document.isEmpty()) {
        fail(error, QCoreApplication::translate("ZipProject", "The project in this ZIP archive contains no timeline"));
        return std::nullopt;
    }
    return data;
}

// Streams one entry into `target` through a QSaveFile: nothing lands unless it checks out.
bool unpackEntry(Opened &archive, const zs::Entry &entry, const QString &target, const QByteArray &sha256,
                 const std::function<bool(qint64)> &advance, QString *error)
{
    if (!QDir().mkpath(QFileInfo(target).absolutePath()))
        return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t create %1").arg(QFileInfo(target).absolutePath()));
    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly))
        return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t write %1").arg(target));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    std::string e;
    bool writeFailed = false;
    const bool ok = zs::readEntry(*archive.file, archive.dir, entry,
                                  [&](const char *data, std::size_t size) {
                                      if (!sha256.isEmpty())
                                          hash.addData(QByteArrayView(data, qsizetype(size)));
                                      if (out.write(data, qint64(size)) != qint64(size)) {
                                          writeFailed = true;
                                          return false;
                                      }
                                      return !advance || advance(qint64(size));
                                  },
                                  &e);
    if (!ok) {
        out.cancelWriting();
        if (writeFailed)
            return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t write %1").arg(target));
        if (e == "cancelled")
            return fail(error, QCoreApplication::translate("ZipProject", "Cancelled"));
        return fail(error, QCoreApplication::translate("ZipProject", "%1 is damaged in this archive: %2").arg(fromUtf8(entry.name), detail(e)));
    }
    if (!sha256.isEmpty() && hash.result() != sha256) {
        out.cancelWriting();
        return fail(error, QCoreApplication::translate("ZipProject", "%1 is corrupt in this project").arg(fromUtf8(entry.name)));
    }
    if (!out.commit())
        return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t finish writing %1").arg(target));
    return true;
}

QString backupName()
{
    return QString::fromLatin1(kBackupPrefix) + QStringLiteral("project-")
           + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"))
           + QStringLiteral(".json");
}

// "media/clip.mp4", or "media/clip~2.mp4" when that is taken.
QString uniqueEntryName(const QString &fileName, const QSet<QString> &used)
{
    QString name = QString::fromLatin1(kMediaPrefix) + fileName;
    if (!used.contains(name))
        return name;
    const QFileInfo info(fileName);
    const QString dir = info.path() == QLatin1String(".") ? QString() : info.path() + QLatin1Char('/');
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    for (int n = 2;; ++n) {
        name = QString::fromLatin1(kMediaPrefix) + dir + info.completeBaseName() + QStringLiteral("~%1").arg(n) + suffix;
        if (!used.contains(name))
            return name;
    }
}

} // namespace

// ── Probing ─────────────────────────────────────────────────────────────────────────────────

bool isZipFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = file.read(4);
    return head == QByteArrayLiteral("PK\x03\x04") || head == QByteArrayLiteral("PK\x05\x06");
}

bool isZipProject(const QString &path)
{
    if (!isZipFile(path))
        return false;
    std::string e;
    const std::optional<zs::Directory> dir = zs::readDirectory(toPath(path), &e);
    return dir && dir->find(kManifestEntry);
}

bool recover(const QString &path, QString *error)
{
    std::string e;
    switch (zs::recoverInterruptedAppend(toPath(path), &e)) {
    case zs::RecoveryStatus::Clean:
    case zs::RecoveryStatus::StaleJournal:
        return true;
    case zs::RecoveryStatus::RolledBack:
        qInfo("ZipProject: %s was restored to its state before an interrupted save",
              qPrintable(QFileInfo(path).fileName()));
        return true;
    case zs::RecoveryStatus::Failed:
        break;
    }
    return fail(error, QCoreApplication::translate("ZipProject", "%1 was being saved when Dafin stopped, and can’t be restored safely: %2")
                           .arg(QFileInfo(path).fileName(), detail(e)));
}

// ── Projects ────────────────────────────────────────────────────────────────────────────────

std::optional<bundle::BundleInfo> readManifest(const QString &path, QString *error)
{
    std::optional<Opened> archive = openArchive(path, error);
    if (!archive)
        return std::nullopt;
    std::optional<ProjectData> data = parseProject(*archive, error);
    if (!data)
        return std::nullopt;
    return data->info;
}

bool extract(const QString &path, const QString &destDir, const bundle::ProgressFn &progress,
             QHash<QString, QString> *pathRemap, QString *error)
{
    std::optional<Opened> archive = openArchive(path, error);
    if (!archive)
        return false;
    std::optional<ProjectData> data = parseProject(*archive, error);
    if (!data)
        return false;
    if (!QDir().mkpath(destDir))
        return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t create %1").arg(destDir));

    qint64 total = 0;
    QSet<QString> targets;
    for (const bundle::MediaEntry &entry : std::as_const(data->info.media)) {
        if (entry.embedded && !bundle::isSequenceMedia(entry) && !targets.contains(entry.fileName)) {
            targets.insert(entry.fileName);
            total += qint64(data->refs.value(entry.fileName).size);
        }
    }

    qint64 done = 0;
    bool cancelled = false;
    const auto advance = [&](qint64 n) {
        done += n;
        if (progress && !progress(done, total))
            cancelled = true;
        return !cancelled;
    };
    QSet<QString> extracted;
    for (const bundle::MediaEntry &entry : std::as_const(data->info.media)) {
        if (!entry.embedded)
            continue;
        const QString target = QDir(destDir).filePath(entry.fileName);
        if (bundle::isSequenceMedia(entry)) {
            // Only the path is remapped; the frames land through their own resource entries.
            if (pathRemap) {
                if (std::optional<ImageSequence> sequence = parseImageSequencePath(entry.originalPath)) {
                    sequence->pattern = target;
                    pathRemap->insert(entry.originalPath, imageSequencePath(*sequence));
                }
            }
            continue;
        }
        if (pathRemap && entry.resourceOf.isEmpty())
            pathRemap->insert(entry.originalPath, target);
        if (extracted.contains(entry.fileName))
            continue;
        extracted.insert(entry.fileName);

        const MediaRef ref = data->refs.value(entry.fileName);
        // Reopening the same archive should not unpack gigabytes it already unpacked.
        const QFileInfo existing(target);
        if (existing.isFile() && quint64(existing.size()) == ref.size) {
            if (!advance(qint64(ref.size)))
                return fail(error, QCoreApplication::translate("ZipProject", "Cancelled"));
            continue;
        }
        const zs::Entry *zipEntry = archive->dir.find(utf8(ref.entry));
        if (!zipEntry || !unpackEntry(*archive, *zipEntry, target, ref.sha256, advance, error))
            return zipEntry ? false : fail(error, QCoreApplication::translate("ZipProject", "%1 is missing from the archive").arg(ref.entry));
    }
    return true;
}

bool write(const QString &path, const bundle::WriteRequest &request, const bundle::ProgressFn &progress,
           QString *error, const WriteOptions &options, SaveKind *kind)
{
    QList<bundle::MediaEntry> media = request.media;
    const QList<bundle::PlannedBlob> plan = bundle::planLayout(media);

    // What is in the file now: media to keep rather than copy again, entries that are not ours.
    std::optional<Opened> previous;
    std::optional<ProjectData> previousProject;
    if (!options.replaceExisting && QFileInfo(path).isFile() && isZipFile(path)) {
        previous = openArchive(path, error);
        if (!previous)
            return false;
        QString ignored;
        previousProject = parseProject(*previous, &ignored);
    }

    // Our entries in the old archive: its manifest, its backups and the media its manifest named.
    // Everything else in it is the user's and stays.
    QSet<QString> previousMediaEntries;
    QHash<QString, MediaRef> reusable; // absolute path of an unpacked copy → its entry
    if (previousProject) {
        // Only this project's own unpacked copies stand for its entries: another project's archive
        // saved over may name files that happen to share a name and a size.
        const bool sameProject = previousProject->info.projectId == request.projectId;
        for (auto it = previousProject->refs.constBegin(); it != previousProject->refs.constEnd(); ++it) {
            previousMediaEntries.insert(it->entry);
            if (!sameProject)
                continue;
            // Its unpacked copy, as the archive was opened…
            if (!options.extractionDir.isEmpty())
                reusable.insert(QFileInfo(QDir(options.extractionDir).filePath(it.key())).absoluteFilePath(), *it);
            // …or the file it was copied from, untouched since (a project saved into the archive
            // in this session, never reopened from it).
            if (!it->source.isEmpty() && it->sourceModified >= 0 && modifiedMs(it->source) == it->sourceModified
                && !reusable.contains(it->source))
                reusable.insert(it->source, *it);
        }
    }
    QStringList keptBackups;
    QList<const zs::Entry *> foreign;
    if (previous) {
        for (const zs::Entry &entry : previous->dir.entries) {
            const QString name = fromUtf8(entry.name);
            if (name == QLatin1String(kManifestEntry))
                continue;
            if (name.startsWith(QLatin1String(kBackupPrefix))) {
                if (previousProject && !entry.isDirectory())
                    keptBackups.append(name);
                else
                    foreign.append(&entry);
                continue;
            }
            if (!previousMediaEntries.contains(name))
                foreign.append(&entry);
        }
    }
    std::sort(keptBackups.begin(), keptBackups.end());
    QStringList droppedBackups;
    while (keptBackups.size() > kKeepManifestBackups - 1)
        droppedBackups.append(keptBackups.takeFirst());

    QSet<QString> usedNames;
    for (const zs::Entry *entry : std::as_const(foreign))
        usedNames.insert(fromUtf8(entry->name));
    for (const QString &name : std::as_const(keptBackups))
        usedNames.insert(name);
    usedNames.insert(QString::fromLatin1(kManifestEntry));

    // Each planned file: kept from the old archive, or new (hashed while it is copied in).
    struct Slot
    {
        QString entry;
        bool reused = false;
        MediaRef ref;
        std::shared_ptr<QCryptographicHash> hash;
        std::shared_ptr<quint64> copied;
        qint64 sourceModified = -1; // of the file as it is being copied
    };
    QList<Slot> fileSlots;
    for (const bundle::PlannedBlob &blob : plan) {
        Slot slot;
        const auto reuse = reusable.constFind(QFileInfo(blob.sourcePath).absoluteFilePath());
        if (reuse != reusable.constEnd() && QFileInfo(blob.sourcePath).size() == qint64(reuse->size)
            && !usedNames.contains(reuse->entry)) {
            slot.reused = true;
            slot.ref = *reuse;
            slot.entry = reuse->entry;
            slot.sourceModified = modifiedMs(blob.sourcePath);
        } else {
            slot.entry = uniqueEntryName(blob.fileName, usedNames);
            slot.hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
            slot.copied = std::make_shared<quint64>(0);
            // Taken before the copy: a file changed while it is copied looks changed next time.
            slot.sourceModified = modifiedMs(blob.sourcePath);
        }
        usedNames.insert(slot.entry);
        fileSlots.append(slot);
    }

    // The manifest, produced after the media so it can state their checksums.
    // Dafin: the history in full (bundle::WriteRequest::writeHistory streams it only into .drift).
    const QJsonObject fullDocument = bundle::documentWithHistory(request);
    const auto manifest = [&]() -> std::optional<std::string> {
        QJsonArray mediaArray;
        for (const bundle::MediaEntry &entry : std::as_const(media)) {
            QJsonObject object{
                {QStringLiteral("originalPath"), entry.originalPath},
                {QStringLiteral("role"), bundle::mediaRoleToString(entry.role)},
                {QStringLiteral("storage"), entry.embedded ? QStringLiteral("embedded") : QStringLiteral("reference")},
            };
            if (!entry.resourceOf.isEmpty())
                object.insert(QStringLiteral("resourceOf"), entry.resourceOf);
            if (entry.embedded) {
                object.insert(QStringLiteral("fileName"), entry.fileName);
                if (entry.blob >= 0 && entry.blob < fileSlots.size()) {
                    const Slot &slot = fileSlots.at(entry.blob);
                    const QByteArray sha = slot.reused ? slot.ref.sha256 : slot.hash->result();
                    const quint64 size = slot.reused ? slot.ref.size : *slot.copied;
                    object.insert(QStringLiteral("entry"), slot.entry);
                    object.insert(QStringLiteral("size"), double(size));
                    object.insert(QStringLiteral("sha256"), QString::fromLatin1(sha.toHex()));
                    if (slot.sourceModified >= 0)
                        object.insert(QStringLiteral("sourceModified"), double(slot.sourceModified));
                }
            }
            mediaArray.append(object);
        }
        QJsonArray addonArray;
        for (const bundle::AddonRef &addon : request.addons) {
            QJsonArray kinds;
            for (const QString &k : addon.kinds)
                kinds.append(k);
            addonArray.append(QJsonObject{{QStringLiteral("id"), addon.id},
                                          {QStringLiteral("version"), addon.version},
                                          {QStringLiteral("name"), addon.name},
                                          {QStringLiteral("kinds"), kinds}});
        }
        const QJsonObject root{
            {QStringLiteral("format"),
             QJsonObject{{QStringLiteral("version"), bundle::formatVersionString()},
                         {QStringLiteral("app"), QStringLiteral("Dafin")},
                         {QStringLiteral("appVersion"), QStringLiteral(DRIFT_VERSION)},
                         {QStringLiteral("container"), QStringLiteral("zip")},
                         {QStringLiteral("containerVersion"), kContainerVersion}}},
            {QStringLiteral("project"),
             QJsonObject{{QStringLiteral("id"), request.projectId},
                         {QStringLiteral("title"), request.title},
                         {QStringLiteral("author"), request.author},
                         {QStringLiteral("description"), request.description},
                         {QStringLiteral("createdAt"), request.createdAt.toString(Qt::ISODate)},
                         {QStringLiteral("modifiedAt"), request.modifiedAt.toString(Qt::ISODate)}}},
            {QStringLiteral("addons"), addonArray},
            {QStringLiteral("media"), mediaArray},
            {QStringLiteral("document"), fullDocument},
        };
        const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
        if (quint64(json.size()) > kMaxManifestSize)
            return std::nullopt;
        return std::string(json.constData(), std::size_t(json.size()));
    };

    const auto newMediaEntry = [&](int i) {
        const Slot &slot = fileSlots.at(i);
        zs::NewEntry entry = zs::NewEntry::fromFile(utf8(slot.entry), toPath(plan.at(i).sourcePath));
        entry.observe = [hash = slot.hash, copied = slot.copied](const char *data, std::size_t size) {
            hash->addData(QByteArrayView(data, qsizetype(size)));
            *copied += size;
        };
        return entry;
    };
    std::optional<zs::NewEntry> backup;
    if (previousProject) {
        backup = zs::NewEntry::fromBytes(utf8(backupName()),
                                         std::string(previousProject->manifestJson.constData(),
                                                     std::size_t(previousProject->manifestJson.size())),
                                         true);
    }

    // ── The fast way: append only what is new.
    const bool canAppend = options.allowAppend && previous && previousProject
                           && previous->dir.deadBytes() < std::max<quint64>(kCompactAbove, previous->dir.fileSize / 4);
    if (canAppend) {
        zs::AppendRequest append;
        QSet<QString> keptMedia;
        for (int i = 0; i < fileSlots.size(); ++i) {
            if (fileSlots.at(i).reused)
                keptMedia.insert(fileSlots.at(i).entry);
            else
                append.add.push_back(newMediaEntry(i));
        }
        if (backup)
            append.add.push_back(*backup);
        append.add.push_back(zs::NewEntry::generated(kManifestEntry, manifest, true));
        for (const QString &name : std::as_const(previousMediaEntries)) {
            if (!keptMedia.contains(name))
                append.remove.push_back(utf8(name));
        }
        for (const QString &name : std::as_const(droppedBackups))
            append.remove.push_back(utf8(name));
        previous.reset(); // the appender opens it itself

        std::string e;
        switch (zs::appendEntries(toPath(path), append, adapt(progress), &e)) {
        case zs::AppendStatus::Appended:
            if (kind)
                *kind = SaveKind::Appended;
            return true;
        case zs::AppendStatus::Cancelled:
            return fail(error, QCoreApplication::translate("ZipProject", "Cancelled"));
        case zs::AppendStatus::Failed:
            return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t save %1: %2").arg(QFileInfo(path).fileName(), detail(e)));
        case zs::AppendStatus::NeedsRewrite:
            qInfo("ZipProject: rewriting %s instead of appending: %s", qPrintable(QFileInfo(path).fileName()),
                  e.c_str());
            break;
        }
        previous = openArchive(path, error);
        if (!previous)
            return false;
        // The directory was read again: point the kept entries at the fresh copy.
        foreign.clear();
        for (const zs::Entry &entry : previous->dir.entries) {
            const QString name = fromUtf8(entry.name);
            if (name != QLatin1String(kManifestEntry) && !name.startsWith(QLatin1String(kBackupPrefix))
                && !previousMediaEntries.contains(name))
                foreign.append(&entry);
        }
    }

    // ── The safe way: a complete new archive, renamed over the old one.
    std::vector<zs::NewEntry> entries;
    for (const zs::Entry *entry : std::as_const(foreign))
        entries.push_back(zs::NewEntry::fromExisting(*entry));
    if (previous) {
        for (const QString &name : std::as_const(keptBackups)) {
            if (const zs::Entry *entry = previous->dir.find(utf8(name)))
                entries.push_back(zs::NewEntry::fromExisting(*entry));
        }
    }
    if (backup)
        entries.push_back(*backup);
    for (int i = 0; i < fileSlots.size(); ++i) {
        if (!fileSlots.at(i).reused) {
            entries.push_back(newMediaEntry(i));
            continue;
        }
        const zs::Entry *entry = previous ? previous->dir.find(utf8(fileSlots.at(i).entry)) : nullptr;
        if (!entry)
            return fail(error, QCoreApplication::translate("ZipProject", "%1 is missing from the archive").arg(fileSlots.at(i).entry));
        entries.push_back(zs::NewEntry::fromExisting(*entry));
    }
    entries.push_back(zs::NewEntry::generated(kManifestEntry, manifest, true));

    const bool fromPrevious = previous.has_value();
    previous.reset();
    if (options.beforeRewrite)
        options.beforeRewrite();
    const zs::Path target = toPath(path);
    std::string e;
    if (!zs::writeArchiveAtomically(target, entries, fromPrevious ? &target : nullptr, adapt(progress), &e)) {
        if (e == "cancelled")
            return fail(error, QCoreApplication::translate("ZipProject", "Cancelled"));
        return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t save %1: %2").arg(QFileInfo(path).fileName(), detail(e)));
    }
    if (kind)
        *kind = SaveKind::Rewritten;
    return true;
}

// ── Any ZIP ─────────────────────────────────────────────────────────────────────────────────

QString kindForName(const QString &name)
{
    static const QSet<QString> video = {
        QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("mkv"), QStringLiteral("webm"),
        QStringLiteral("avi"), QStringLiteral("m4v"), QStringLiteral("mts"), QStringLiteral("m2ts"),
        QStringLiteral("mxf"), QStringLiteral("wmv"), QStringLiteral("flv"), QStringLiteral("mpg"),
        QStringLiteral("mpeg"), QStringLiteral("3gp"), QStringLiteral("ts"), QStringLiteral("gif"),
    };
    static const QSet<QString> audio = {
        QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("ogg"),
        QStringLiteral("opus"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("aiff"),
        QStringLiteral("aif"), QStringLiteral("wma"),
    };
    static const QSet<QString> image = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp"),
        QStringLiteral("bmp"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("heic"),
        QStringLiteral("heif"), QStringLiteral("svg"), QStringLiteral("exr"), QStringLiteral("tga"),
        QStringLiteral("psd"), QStringLiteral("avif"),
    };
    static const QSet<QString> font = {QStringLiteral("ttf"), QStringLiteral("otf"), QStringLiteral("woff"),
                                       QStringLiteral("woff2"), QStringLiteral("ttc")};
    static const QSet<QString> subtitle = {QStringLiteral("srt"), QStringLiteral("vtt"), QStringLiteral("ass"),
                                           QStringLiteral("ssa")};
    const QString suffix = QFileInfo(name).suffix().toLower();
    if (video.contains(suffix))
        return QStringLiteral("video");
    if (audio.contains(suffix))
        return QStringLiteral("audio");
    if (image.contains(suffix))
        return QStringLiteral("image");
    if (font.contains(suffix))
        return QStringLiteral("font");
    if (suffix == QLatin1String("lottie"))
        return QStringLiteral("lottie");
    if (subtitle.contains(suffix))
        return QStringLiteral("subtitle");
    if (suffix == QLatin1String("drift"))
        return QStringLiteral("project");
    return QStringLiteral("other");
}

QList<ArchiveItem> listArchive(const QString &path, QString *error)
{
    std::optional<Opened> archive = openArchive(path, error);
    if (!archive)
        return {};
    QList<ArchiveItem> items;
    for (const zs::Entry &entry : archive->dir.entries) {
        const QString name = fromUtf8(entry.name);
        if (entry.isDirectory() || name.startsWith(QLatin1String("dafin/")) || !zs::isSafeName(entry.name))
            continue;
        // macOS zips carry resource forks under __MACOSX/; nobody wants those.
        if (name.startsWith(QLatin1String("__MACOSX/")) || QFileInfo(name).fileName().startsWith(QLatin1String("._")))
            continue;
        ArchiveItem item;
        item.name = name;
        item.kind = kindForName(name);
        item.size = entry.size;
        item.stored = entry.method == zs::kMethodStored && !entry.isEncrypted();
        item.readable = entry.isReadable();
        items.append(item);
    }
    return items;
}

QStringList extractEntries(const QString &path, const QStringList &names, const QString &destDir,
                           const bundle::ProgressFn &progress, QString *error)
{
    std::optional<Opened> archive = openArchive(path, error);
    if (!archive)
        return {};
    QList<const zs::Entry *> wanted;
    qint64 total = 0;
    for (const QString &name : names) {
        const zs::Entry *entry = archive->dir.find(utf8(name));
        if (!entry || entry->isDirectory()) {
            fail(error, QCoreApplication::translate("ZipProject", "%1 is not in this archive").arg(name));
            return {};
        }
        if (!zs::isSafeName(entry->name)) {
            fail(error, QCoreApplication::translate("ZipProject", "Unsafe file name in archive: %1").arg(name));
            return {};
        }
        if (!entry->isReadable()) {
            fail(error, QCoreApplication::translate("ZipProject", "%1 is encrypted or uses a compression Dafin can’t read").arg(name));
            return {};
        }
        wanted.append(entry);
        total += qint64(entry->size);
    }

    qint64 done = 0;
    bool cancelled = false;
    const auto advance = [&](qint64 n) {
        done += n;
        if (progress && !progress(done, total))
            cancelled = true;
        return !cancelled;
    };
    QStringList paths;
    for (const zs::Entry *entry : std::as_const(wanted)) {
        const QString target = QDir(destDir).filePath(fromUtf8(entry->name));
        const QFileInfo existing(target);
        if (!(existing.isFile() && quint64(existing.size()) == entry->size)) {
            if (!unpackEntry(*archive, *entry, target, {}, advance, error))
                return {};
        } else if (!advance(qint64(entry->size))) {
            fail(error, QCoreApplication::translate("ZipProject", "Cancelled"));
            return {};
        }
        paths.append(target);
    }
    return paths;
}

std::optional<QByteArray> readEntry(const QString &path, const QString &name, qint64 maxSize, QString *error)
{
    std::optional<Opened> archive = openArchive(path, error);
    if (!archive)
        return std::nullopt;
    const zs::Entry *entry = archive->dir.find(utf8(name));
    if (!entry) {
        fail(error, QCoreApplication::translate("ZipProject", "%1 is not in this archive").arg(name));
        return std::nullopt;
    }
    std::string e;
    const std::optional<std::string> data =
        zs::readEntryToMemory(*archive->file, archive->dir, *entry, quint64(std::max<qint64>(0, maxSize)), &e);
    if (!data) {
        fail(error, QCoreApplication::translate("ZipProject", "Couldn’t read %1: %2").arg(name, detail(e)));
        return std::nullopt;
    }
    return QByteArray(data->data(), qsizetype(data->size()));
}

bool addFiles(const QString &path, const QList<QPair<QString, QString>> &files, bool allowAppend,
              const bundle::ProgressFn &progress, QString *error, SaveKind *kind)
{
    QSet<QString> names;
    std::vector<zs::NewEntry> added;
    for (const auto &[name, source] : files) {
        if (!zs::isSafeName(utf8(name)) || name.endsWith(QLatin1Char('/')) || name == QLatin1String(kManifestEntry))
            return fail(error, QCoreApplication::translate("ZipProject", "Unsafe file name in archive: %1").arg(name));
        if (!QFileInfo(source).isFile())
            return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t read %1").arg(source));
        if (names.contains(name))
            return fail(error, QCoreApplication::translate("ZipProject", "%1 is added twice").arg(name));
        names.insert(name);
        added.push_back(zs::NewEntry::fromFile(utf8(name), toPath(source)));
    }
    const zs::Path target = toPath(path);
    std::string e;

    if (!QFileInfo::exists(path)) {
        if (!zs::writeArchiveAtomically(target, added, nullptr, adapt(progress), &e))
            return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t create %1: %2").arg(QFileInfo(path).fileName(), detail(e)));
        if (kind)
            *kind = SaveKind::Rewritten;
        return true;
    }
    if (!recover(path, error))
        return false;

    if (allowAppend) {
        zs::AppendRequest append;
        append.add = added;
        switch (zs::appendEntries(target, append, adapt(progress), &e)) {
        case zs::AppendStatus::Appended:
            if (kind)
                *kind = SaveKind::Appended;
            return true;
        case zs::AppendStatus::Cancelled:
            return fail(error, QCoreApplication::translate("ZipProject", "Cancelled"));
        case zs::AppendStatus::Failed:
            return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t add to %1: %2").arg(QFileInfo(path).fileName(), detail(e)));
        case zs::AppendStatus::NeedsRewrite:
            break;
        }
    }

    std::optional<Opened> archive = openArchive(path, error);
    if (!archive)
        return false;
    std::vector<zs::NewEntry> entries;
    for (const zs::Entry &entry : archive->dir.entries) {
        if (!names.contains(fromUtf8(entry.name)))
            entries.push_back(zs::NewEntry::fromExisting(entry));
    }
    entries.insert(entries.end(), added.begin(), added.end());
    archive.reset();
    if (!zs::writeArchiveAtomically(target, entries, &target, adapt(progress), &e))
        return fail(error, QCoreApplication::translate("ZipProject", "Couldn’t add to %1: %2").arg(QFileInfo(path).fileName(), detail(e)));
    if (kind)
        *kind = SaveKind::Rewritten;
    return true;
}

} // namespace drift::zipproject
