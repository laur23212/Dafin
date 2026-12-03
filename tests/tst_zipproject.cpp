// Dafin: projects kept in ZIP archives (engine/project/ZipProject.*) — opening, unpacking only what
// is needed, saving by rewrite or by append, keeping what is not ours, and browsing any ZIP.

#include "core/base/zip/ZipStore.h"
#include "engine/project/ProjectBundle.h"
#include "engine/project/ZipProject.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include <zlib.h>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

using namespace drift;
using namespace drift::zipproject;

class TestZipProject : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void roundTripsLikeADriftFile();
    void opensOnlyZipProjects();
    void unpacksOnceAndChecksEveryFile();
    void rewriteKeepsMediaAndForeignEntries();
    void appendWritesOnlyWhatIsNew();
    void appendKeepsFiveManifestBackups();
    void savingAgainReusesUnchangedSources();
    void saveAsOverAnotherArchiveReplacesIt();
    void hardLinkedArchiveIsRewrittenNotAppended();
    void interruptedAppendIsRolledBackOnOpen();
    void corruptMediaIsRefused();
    void newerFormatIsRefused();
    void browsesAnyZip();
    void addsFilesToAnyZip();

private:
    QString source(const QString &name, const QByteArray &bytes) const;
    bundle::WriteRequest request(const QJsonObject &document) const;
    QByteArray entryBytes(const QString &zip, const QString &name) const;

    QTemporaryDir m_tmp;
    QString m_video, m_audio, m_lottie, m_lottieImage, m_face;
};

void TestZipProject::init()
{
    QVERIFY(m_tmp.isValid());
    QByteArray video(3 * 1024 * 1024 + 11, Qt::Uninitialized);
    for (char &c : video)
        c = char(QRandomGenerator::global()->generate());
    m_video = source(QStringLiteral("src/clip.mp4"), video);
    m_audio = source(QStringLiteral("src/music/track.mp3"), QByteArray(200000, 'm'));
    m_lottie = source(QStringLiteral("src/anim/anim.json"), "{\"assets\":[{\"u\":\"images/\",\"p\":\"a.png\"}]}");
    m_lottieImage = source(QStringLiteral("src/anim/images/a.png"), QByteArray(5000, 'p'));
    m_face = source(QStringLiteral("cache/face.json"), QByteArray(40000, 'f'));
}

QString TestZipProject::source(const QString &name, const QByteArray &bytes) const
{
    const QString path = m_tmp.filePath(name);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        return {};
    return path;
}

bundle::WriteRequest TestZipProject::request(const QJsonObject &document) const
{
    bundle::WriteRequest r;
    r.projectId = QStringLiteral("0b6c2b7e-5d55-4d1c-a1a1-123456789abc");
    r.title = QStringLiteral("Trip");
    r.createdAt = r.modifiedAt = QDateTime::currentDateTimeUtc();
    r.document = document;
    const auto add = [&](const QString &path, bundle::MediaRole role, bool embedded, const QString &of = {}) {
        bundle::MediaEntry e;
        e.originalPath = path;
        e.role = role;
        e.embedded = embedded;
        e.resourceOf = of;
        r.media.append(e);
    };
    add(m_video, bundle::MediaRole::Source, true);
    add(m_audio, bundle::MediaRole::Source, false); // referenced, stays outside
    add(m_lottie, bundle::MediaRole::Source, true);
    add(m_lottieImage, bundle::MediaRole::Source, true, m_lottie);
    add(m_face, bundle::MediaRole::FaceTrack, true);
    return r;
}

QByteArray TestZipProject::entryBytes(const QString &zip, const QString &name) const
{
    QString error;
    const auto data = readEntry(zip, name, 1 << 30, &error);
    return data ? *data : QByteArray();
}

static QByteArray fileBytes(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void TestZipProject::roundTripsLikeADriftFile()
{
    const QString zip = m_tmp.filePath(QStringLiteral("Trip.zip"));
    QString error;
    SaveKind kind = SaveKind::Appended;
    QVERIFY2(zipproject::write(zip, request(QJsonObject{{QStringLiteral("tracks"), 2}}), {}, &error, {}, &kind), qPrintable(error));
    QCOMPARE(kind, SaveKind::Rewritten);

    const auto info = zipproject::readManifest(zip, &error);
    QVERIFY2(info, qPrintable(error));
    QCOMPARE(info->title, QStringLiteral("Trip"));
    QCOMPARE(info->document.value(QStringLiteral("tracks")).toInt(), 2);
    QCOMPARE(info->media.size(), 5);
    QVERIFY(info->embeddedBytes > 3u * 1024 * 1024);

    // Media is stored (readable in place), the manifest deflated, and any unzip tool sees files.
    std::string e;
    const auto dir = zipstore::readDirectory(zipstore::Path(zip.toStdU16String()), &e);
    QVERIFY(dir);
    const zipstore::Entry *video = dir->find("media/clip.mp4");
    QVERIFY(video);
    QCOMPARE(video->method, zipstore::kMethodStored);
    QCOMPARE(dir->find(kManifestEntry)->method, zipstore::kMethodDeflate);
    QVERIFY(dir->find("media/anim/images/a.png"));
    QCOMPARE(entryBytes(zip, QStringLiteral("media/clip.mp4")), fileBytes(m_video));

    const QString dest = m_tmp.filePath(QStringLiteral("unpacked"));
    QHash<QString, QString> remap;
    QVERIFY2(zipproject::extract(zip, dest, {}, &remap, &error), qPrintable(error));
    QCOMPARE(fileBytes(remap.value(m_video)), fileBytes(m_video));
    QCOMPARE(fileBytes(remap.value(m_face)), fileBytes(m_face));
    QVERIFY(!remap.contains(m_audio));
    // A document's resources land beside it with the same relative layout.
    QCOMPARE(fileBytes(QFileInfo(remap.value(m_lottie)).absolutePath() + QStringLiteral("/images/a.png")),
             fileBytes(m_lottieImage));
}

void TestZipProject::opensOnlyZipProjects()
{
    const QString zip = m_tmp.filePath(QStringLiteral("p.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("a"), 1}}), {}, &error));
    QVERIFY(isZipFile(zip));
    QVERIFY(isZipProject(zip));

    const QString plain = m_tmp.filePath(QStringLiteral("plain.zip"));
    QVERIFY(addFiles(plain, {{QStringLiteral("x.mp4"), m_video}}, false, {}, &error));
    QVERIFY(isZipFile(plain));
    QVERIFY(!isZipProject(plain));
    QVERIFY(!zipproject::readManifest(plain, &error));
    QVERIFY(error.contains(QStringLiteral("not a Dafin project")));
    QVERIFY(!isZipFile(m_video));
}

void TestZipProject::unpacksOnceAndChecksEveryFile()
{
    const QString zip = m_tmp.filePath(QStringLiteral("once.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("a"), 1}}), {}, &error));
    const QString dest = m_tmp.filePath(QStringLiteral("once"));
    QHash<QString, QString> remap;
    QVERIFY(zipproject::extract(zip, dest, {}, &remap, &error));
    const QDateTime first = QFileInfo(remap.value(m_video)).lastModified();
    QTest::qWait(20);
    qint64 reported = 0;
    QVERIFY(zipproject::extract(zip, dest, [&](qint64 done, qint64) { reported = done; return true; }, &remap, &error));
    QCOMPARE(QFileInfo(remap.value(m_video)).lastModified(), first); // not written again
    QVERIFY(reported > 0);
}

void TestZipProject::rewriteKeepsMediaAndForeignEntries()
{
    const QString zip = m_tmp.filePath(QStringLiteral("keep.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error));
    // The user put their own things in the archive with another tool.
    QVERIFY(addFiles(zip, {{QStringLiteral("notes/readme.txt"), source(QStringLiteral("r.txt"), "mine")}}, false, {}, &error));

    // Opened: media unpacked, paths remapped (what ProjectFileController does).
    const QString dest = m_tmp.filePath(QStringLiteral("keep-media"));
    QHash<QString, QString> remap;
    QVERIFY(zipproject::extract(zip, dest, {}, &remap, &error));
    bundle::WriteRequest next = request(QJsonObject{{QStringLiteral("v"), 2}});
    for (bundle::MediaEntry &e : next.media) {
        e.originalPath = remap.value(e.originalPath, e.originalPath);
        if (!e.resourceOf.isEmpty())
            e.resourceOf = remap.value(e.resourceOf, e.resourceOf);
    }
    // Resources resolve beside their (now unpacked) document.
    next.media[3].originalPath = QFileInfo(next.media[2].originalPath).absolutePath() + QStringLiteral("/images/a.png");
    WriteOptions options;
    options.extractionDir = dest;
    bool backedUp = false;
    options.beforeRewrite = [&] { backedUp = true; };
    QVERIFY2(zipproject::write(zip, next, {}, &error, options), qPrintable(error));
    QVERIFY(backedUp);

    const auto info = zipproject::readManifest(zip, &error);
    QVERIFY2(info, qPrintable(error));
    QCOMPARE(info->document.value(QStringLiteral("v")).toInt(), 2);
    QCOMPARE(entryBytes(zip, QStringLiteral("notes/readme.txt")), QByteArray("mine"));
    QCOMPARE(entryBytes(zip, QStringLiteral("media/clip.mp4")), fileBytes(m_video));
    // Exactly one copy of the video: kept, not added under a second name.
    std::string e;
    const auto dir = zipstore::readDirectory(zipstore::Path(zip.toStdU16String()), &e);
    int videos = 0;
    for (const auto &entry : dir->entries)
        videos += entry.size == quint64(fileBytes(m_video).size());
    QCOMPARE(videos, 1);
    // The previous manifest is kept as a backup inside the archive.
    QVERIFY(std::any_of(dir->entries.begin(), dir->entries.end(),
                        [](const zipstore::Entry &x) { return x.name.rfind("dafin/backups/project-", 0) == 0; }));
}

void TestZipProject::appendWritesOnlyWhatIsNew()
{
    const QString zip = m_tmp.filePath(QStringLiteral("fast.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error));
    const QString dest = m_tmp.filePath(QStringLiteral("fast-media"));
    QHash<QString, QString> remap;
    QVERIFY(zipproject::extract(zip, dest, {}, &remap, &error));
    const QByteArray before = fileBytes(zip);

    bundle::WriteRequest next = request(QJsonObject{{QStringLiteral("v"), 2}});
    for (bundle::MediaEntry &e : next.media) {
        e.originalPath = remap.value(e.originalPath, e.originalPath);
        if (!e.resourceOf.isEmpty())
            e.resourceOf = remap.value(e.resourceOf, e.resourceOf);
    }
    next.media[3].originalPath = QFileInfo(next.media[2].originalPath).absolutePath() + QStringLiteral("/images/a.png");
    // And a new sticker.
    bundle::MediaEntry sticker;
    sticker.originalPath = source(QStringLiteral("src/sticker.png"), QByteArray(7000, 's'));
    sticker.embedded = true;
    next.media.append(sticker);

    WriteOptions options;
    options.extractionDir = dest;
    options.allowAppend = true;
    bool rewrote = false;
    options.beforeRewrite = [&] { rewrote = true; };
    SaveKind kind = SaveKind::Rewritten;
    QVERIFY2(zipproject::write(zip, next, {}, &error, options, &kind), qPrintable(error));
    QCOMPARE(kind, SaveKind::Appended);
    QVERIFY(!rewrote);

    const QByteArray after = fileBytes(zip);
    QVERIFY(after.startsWith(before));                 // not one old byte touched
    QVERIFY(after.size() - before.size() < 200 * 1024); // the 3 MiB video was not written again
    QVERIFY(!QFileInfo::exists(zip + QStringLiteral(".dafin-journal")));
    const auto info = zipproject::readManifest(zip, &error);
    QVERIFY2(info, qPrintable(error));
    QCOMPARE(info->document.value(QStringLiteral("v")).toInt(), 2);
    QHash<QString, QString> remap2;
    QVERIFY2(zipproject::extract(zip, m_tmp.filePath(QStringLiteral("fast-2")), {}, &remap2, &error), qPrintable(error));
    QCOMPARE(fileBytes(remap2.value(sticker.originalPath)), QByteArray(7000, 's'));
    QCOMPARE(fileBytes(remap2.value(next.media[0].originalPath)), fileBytes(m_video));
}

void TestZipProject::appendKeepsFiveManifestBackups()
{
    const QString zip = m_tmp.filePath(QStringLiteral("many.zip"));
    QString error;
    WriteOptions options;
    options.allowAppend = true;
    for (int v = 1; v <= 8; ++v) {
        QVERIFY2(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), v}}), {}, &error, options), qPrintable(error));
        QTest::qWait(2); // backup names carry milliseconds
    }
    std::string e;
    const auto dir = zipstore::readDirectory(zipstore::Path(zip.toStdU16String()), &e);
    QVERIFY(dir);
    int backups = 0;
    for (const auto &entry : dir->entries)
        backups += entry.name.rfind("dafin/backups/", 0) == 0;
    QCOMPARE(backups, kKeepManifestBackups);
    QCOMPARE(zipproject::readManifest(zip, &error)->document.value(QStringLiteral("v")).toInt(), 8);
}

void TestZipProject::savingAgainReusesUnchangedSources()
{
    // Save As into a ZIP, keep editing, save again: the media is still the user's own files, never
    // reopened from the archive, and nothing of it is written again.
    const QString zip = m_tmp.filePath(QStringLiteral("session.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error));
    const qint64 first = QFileInfo(zip).size();
    WriteOptions options;
    options.allowAppend = true;
    SaveKind kind = SaveKind::Rewritten;
    QVERIFY2(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 2}}), {}, &error, options, &kind),
             qPrintable(error));
    QCOMPARE(kind, SaveKind::Appended);
    QVERIFY(QFileInfo(zip).size() - first < 100 * 1024);

    // A source that changed is copied again.
    QTest::qWait(1100); // a different modification time on coarse file systems
    source(QStringLiteral("cache/face.json"), QByteArray(40000, 'g'));
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 3}}), {}, &error, options));
    QHash<QString, QString> remap;
    QVERIFY2(zipproject::extract(zip, m_tmp.filePath(QStringLiteral("session-x")), {}, &remap, &error), qPrintable(error));
    QCOMPARE(fileBytes(remap.value(m_face)), QByteArray(40000, 'g'));
    QCOMPARE(fileBytes(remap.value(m_video)), fileBytes(m_video));
}

void TestZipProject::saveAsOverAnotherArchiveReplacesIt()
{
    const QString zip = m_tmp.filePath(QStringLiteral("other.zip"));
    QString error;
    QVERIFY(addFiles(zip, {{QStringLiteral("theirs/a.txt"), source(QStringLiteral("a.txt"), "theirs")}}, false, {}, &error));
    WriteOptions options;
    options.replaceExisting = true;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error, options));
    QVERIFY(entryBytes(zip, QStringLiteral("theirs/a.txt")).isEmpty());
    QVERIFY(zipproject::readManifest(zip, &error));
}

void TestZipProject::hardLinkedArchiveIsRewrittenNotAppended()
{
#ifdef Q_OS_WIN
    QSKIP("hard links via QFile::link are shortcuts on Windows");
#else
    const QString zip = m_tmp.filePath(QStringLiteral("linked.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error));
    const QString backup = m_tmp.filePath(QStringLiteral("linked-backup.zip"));
    QVERIFY(::link(QFile::encodeName(zip).constData(), QFile::encodeName(backup).constData()) == 0);
    const QByteArray original = fileBytes(backup);

    WriteOptions options;
    options.allowAppend = true;
    bool rewrote = false;
    options.beforeRewrite = [&] { rewrote = true; };
    SaveKind kind = SaveKind::Appended;
    QVERIFY2(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 2}}), {}, &error, options, &kind), qPrintable(error));
    QCOMPARE(kind, SaveKind::Rewritten);
    QVERIFY(rewrote);
    QCOMPARE(fileBytes(backup), original); // the backup still holds version 1
    QCOMPARE(zipproject::readManifest(backup, &error)->document.value(QStringLiteral("v")).toInt(), 1);
    QCOMPARE(zipproject::readManifest(zip, &error)->document.value(QStringLiteral("v")).toInt(), 2);
#endif
}

void TestZipProject::interruptedAppendIsRolledBackOnOpen()
{
    const QString zip = m_tmp.filePath(QStringLiteral("cut.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error));
    const QByteArray good = fileBytes(zip);

    // What a save cut off half way leaves: the journal, then half an entry past the old end.
    QByteArray journal("DAFINZJ1");
    const auto put = [&](quint64 v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            journal.append(char((v >> (8 * i)) & 0xff));
    };
    const quint64 tailLen = qMin<quint64>(good.size(), 64 * 1024);
    put(quint64(good.size()), 8);
    put(tailLen, 4);
    put(crc32(0, reinterpret_cast<const Bytef *>(good.constData() + good.size() - tailLen), uInt(tailLen)), 4);
    put(crc32(0, reinterpret_cast<const Bytef *>(journal.constData()), 24), 4);
    QFile j(zip + QStringLiteral(".dafin-journal"));
    QVERIFY(j.open(QIODevice::WriteOnly) && j.write(journal) == journal.size());
    j.close();
    QFile f(zip);
    QVERIFY(f.open(QIODevice::Append));
    f.write(QByteArray("PK\x03\x04") + QByteArray(100000, '\xAB'));
    f.close();

    const auto info = zipproject::readManifest(zip, &error);
    QVERIFY2(info, qPrintable(error));
    QCOMPARE(info->document.value(QStringLiteral("v")).toInt(), 1);
    QCOMPARE(fileBytes(zip), good);
    QVERIFY(!QFileInfo::exists(zip + QStringLiteral(".dafin-journal")));
}

void TestZipProject::corruptMediaIsRefused()
{
    const QString zip = m_tmp.filePath(QStringLiteral("bad.zip"));
    QString error;
    QVERIFY(zipproject::write(zip, request(QJsonObject{{QStringLiteral("v"), 1}}), {}, &error));
    {
        QFile f(zip);
        QVERIFY(f.open(QIODevice::ReadWrite));
        f.seek(2 * 1024 * 1024); // inside the stored video
        char c = 0;
        f.getChar(&c);
        f.seek(2 * 1024 * 1024);
        f.putChar(char(c ^ 0x11));
    }
    QHash<QString, QString> remap;
    const QString dest = m_tmp.filePath(QStringLiteral("bad-media"));
    QVERIFY(!zipproject::extract(zip, dest, {}, &remap, &error));
    QVERIFY2(error.contains(QStringLiteral("clip.mp4")), qPrintable(error));
    QVERIFY(!QFileInfo::exists(dest + QStringLiteral("/clip.mp4"))); // nothing half-checked lands
}

void TestZipProject::newerFormatIsRefused()
{
    const QString zip = m_tmp.filePath(QStringLiteral("newer.zip"));
    const QString manifest = source(QStringLiteral("newer.json"),
                                    QJsonDocument(QJsonObject{
                                                      {QStringLiteral("format"), QJsonObject{{QStringLiteral("version"), QStringLiteral("99.0.0")}}},
                                                      {QStringLiteral("project"), QJsonObject{{QStringLiteral("id"), QStringLiteral("x")}}},
                                                      {QStringLiteral("document"), QJsonObject{{QStringLiteral("a"), 1}}},
                                                  })
                                        .toJson());
    QString error;
    QVERIFY(addFiles(zip, {{QString::fromLatin1(kManifestEntry) + QStringLiteral("x"), manifest}}, false, {}, &error));
    // addFiles refuses the manifest name itself, so rename through the store.
    std::string e;
    const zipstore::Path p(zip.toStdU16String());
    const auto dir = zipstore::readDirectory(p, &e);
    QVERIFY(zipstore::writeArchiveAtomically(p, {zipstore::NewEntry::fromExisting(dir->entries.front(), kManifestEntry)}, &p, {}, &e));
    QVERIFY(!zipproject::readManifest(zip, &error));
    QVERIFY2(error.contains(QStringLiteral("newer version")), qPrintable(error));
}

void TestZipProject::browsesAnyZip()
{
    const QString zip = m_tmp.filePath(QStringLiteral("pack.zip"));
    QString error;
    QVERIFY(addFiles(zip,
                     {{QStringLiteral("Footage/clip.mp4"), m_video},
                      {QStringLiteral("Music/track.mp3"), m_audio},
                      {QStringLiteral("Stickers/a.png"), m_lottieImage},
                      {QStringLiteral("__MACOSX/Stickers/._a.png"), m_lottieImage},
                      {QStringLiteral("Fonts/Brand.otf"), m_face}},
                     false, {}, &error));
    const QList<ArchiveItem> items = listArchive(zip, &error);
    QCOMPARE(items.size(), 4);
    QCOMPARE(items.at(0).kind, QStringLiteral("video"));
    QVERIFY(items.at(0).stored);
    QCOMPARE(items.at(0).size, quint64(fileBytes(m_video).size()));
    QCOMPARE(items.at(1).kind, QStringLiteral("audio"));
    QCOMPARE(items.at(2).kind, QStringLiteral("image"));
    QCOMPARE(items.at(3).kind, QStringLiteral("font"));

    // Only what is picked is unpacked.
    const QString dest = m_tmp.filePath(QStringLiteral("picked"));
    const QStringList paths = extractEntries(zip, {QStringLiteral("Music/track.mp3")}, dest, {}, &error);
    QCOMPARE(paths.size(), 1);
    QCOMPARE(fileBytes(paths.first()), fileBytes(m_audio));
    QVERIFY(!QFileInfo::exists(dest + QStringLiteral("/Footage/clip.mp4")));
    QVERIFY(extractEntries(zip, {QStringLiteral("../evil")}, dest, {}, &error).isEmpty());
    QCOMPARE(readEntry(zip, QStringLiteral("Stickers/a.png"), 1 << 20, &error).value_or(QByteArray()),
             fileBytes(m_lottieImage));
    QVERIFY(!readEntry(zip, QStringLiteral("Footage/clip.mp4"), 1000, &error)); // over the limit
}

void TestZipProject::addsFilesToAnyZip()
{
    const QString zip = m_tmp.filePath(QStringLiteral("grow.zip"));
    QString error;
    QVERIFY(addFiles(zip, {{QStringLiteral("Footage/clip.mp4"), m_video}}, false, {}, &error));
    const QByteArray before = fileBytes(zip);

    SaveKind kind = SaveKind::Rewritten;
    QVERIFY(addFiles(zip, {{QStringLiteral("Stickers/pack.json"), m_face}}, true, {}, &error, &kind));
    QCOMPARE(kind, SaveKind::Appended);
    QVERIFY(fileBytes(zip).startsWith(before));
    QVERIFY(addFiles(zip, {{QStringLiteral("Stickers/s.png"), m_lottieImage}}, false, {}, &error, &kind));
    QCOMPARE(kind, SaveKind::Rewritten);
    const QList<ArchiveItem> items = listArchive(zip, &error);
    QCOMPARE(items.size(), 3);
    QCOMPARE(entryBytes(zip, QStringLiteral("Footage/clip.mp4")), fileBytes(m_video));
    QVERIFY(!addFiles(zip, {{QStringLiteral("../x"), m_video}}, true, {}, &error));
}

QTEST_GUILESS_MAIN(TestZipProject)
#include "tst_zipproject.moc"
