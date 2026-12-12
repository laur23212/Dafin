// Dafin: the media reference collector (core/project/MediaReferences) and the guarded cleanup of the
// online downloads folder (app/online/library/SessionFiles). Original fixtures in disposable temp
// folders only; no network, no symlinks.
#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

#include "app/online/library/SessionFiles.h"
#include "core/project/MediaReferences.h"
#include "core/project/Project.h"
#include "core/project/clip/Clip.h"

using namespace drift::refs;
namespace session = dafin::assets::session;

namespace {

drift::Clip clipAt(const QString &id, const QString &path)
{
    drift::Clip clip;
    clip.id = id;
    clip.type = drift::ClipType::Image;
    clip.path = path;
    clip.timelineStart = 0;
    clip.timelineDuration = drift::secondsToUs(2.0);
    clip.srcOut = clip.timelineDuration;
    return clip;
}

void touch(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
}

session::KeepCheck checkFor(const Collection &references)
{
    return [references](const QStringList &candidates) {
        const KeepDecision decided = decideKeep(candidates, references);
        session::KeepDecision out;
        out.complete = decided.complete;
        out.reason = decided.reason;
        out.keep = decided.keep;
        out.why = decided.why;
        return out;
    };
}

const Reference *find(const Collection &c, const QString &path)
{
    for (const Reference &r : c.references) {
        if (r.path == path)
            return &r;
    }
    return nullptr;
}

} // namespace

class MediaReferencesTest : public QObject
{
    Q_OBJECT

private slots:
    void tagsEveryPlaceAndKind();
    void neverChangesTheProject();
    void referenceLimitMakesItIncomplete();
    void unreadableDocumentsAreIncomplete();
    void documentsAndManifestsAreCollected();

    void cleanupKeepsFilesBesideAReferencedModel();
    void cleanupKeepsInactiveWorkspaceReference();
    void cleanupKeepsNestedSequenceReference();
    void cleanupKeepsRedoHistoryReference();
    void cleanupKeepsBackupAndRecoveryReferences();
    void corruptEnvelopeDeletesNothing();
    void noCheckDeletesNothing();
    void unusedFilesGo();
    void filesBesideAUsedLottieStay();
    void filesOutsideTheFolderAreNeverTouched();
};

void MediaReferencesTest::tagsEveryPlaceAndKind()
{
    drift::Project project;
    drift::MediaAsset asset;
    asset.path = QStringLiteral("/m/source.mp4");
    asset.thumbnailPath = QStringLiteral("/cache/thumb.png");
    asset.kind = drift::MediaKind::Video;
    project.addAsset(asset);

    drift::Clip open = clipAt(QStringLiteral("c1"), QStringLiteral("/m/open.png"));
    open.mask.mediaPath = QStringLiteral("/derived/matte.mkv");
    open.faceTrackPath = QStringLiteral("/derived/face.json");
    open.mogrt.templatePath = QStringLiteral("/templates/title.mogrt");
    drift::Effect effect;
    effect.catalogId = QStringLiteral("face-prop");
    effect.parameters.insert(QStringLiteral("model"), QStringLiteral("/models/hat.glb"));
    open.effects.append(effect);
    project.tracks()[0].clips.append(open);

    const QString sequenceId = project.addSequence(
        drift::TrackList{drift::Track{.type = drift::TrackType::Video,
                                      .clips = {clipAt(QStringLiteral("n1"), QStringLiteral("/m/nested.png"))}}});
    QVERIFY(!sequenceId.isEmpty());

    project.ensureWorkspaces(QStringLiteral("Main timeline"));
    drift::TimelineWorkspace other;
    other.name = QStringLiteral("Timeline 2");
    other.tracks = {drift::Track{.type = drift::TrackType::Video,
                                 .clips = {clipAt(QStringLiteral("w1"), QStringLiteral("/m/other.png"))}}};
    project.addWorkspace(other);

    const Collection c = collectProject(project);
    QVERIFY(c.complete);
    QCOMPARE(find(c, QStringLiteral("/m/source.mp4"))->kind, Kind::Source);
    QCOMPARE(find(c, QStringLiteral("/cache/thumb.png"))->kind, Kind::Cache);
    QCOMPARE(find(c, QStringLiteral("/m/open.png"))->place, Place::Current);
    QCOMPARE(find(c, QStringLiteral("/derived/matte.mkv"))->kind, Kind::Derived);
    QCOMPARE(find(c, QStringLiteral("/derived/face.json"))->kind, Kind::Derived);
    QCOMPARE(find(c, QStringLiteral("/templates/title.mogrt"))->kind, Kind::Template);
    QCOMPARE(find(c, QStringLiteral("/models/hat.glb"))->kind, Kind::Model);
    const Reference *nested = find(c, QStringLiteral("/m/nested.png"));
    QVERIFY(nested);
    QCOMPARE(nested->place, Place::Sequence);
    QCOMPARE(nested->where, sequenceId);
    const Reference *workspace = find(c, QStringLiteral("/m/other.png"));
    QVERIFY(workspace);
    QCOMPARE(workspace->place, Place::Workspace);
    QCOMPARE(workspace->where, QStringLiteral("Timeline 2"));

    // Another copy of the project: every reference gets that place, the timeline named after it.
    const Collection pending = collectProject(project, Place::PendingSave, QStringLiteral("save"));
    QCOMPARE(find(pending, QStringLiteral("/m/other.png"))->place, Place::PendingSave);
    QVERIFY(find(pending, QStringLiteral("/m/other.png"))->where.contains(QStringLiteral("Timeline 2")));
}

void MediaReferencesTest::neverChangesTheProject()
{
    drift::Project project;
    project.tracks()[0].clips.append(clipAt(QStringLiteral("c1"), QStringLiteral("/m/a.png")));
    const QString before = project.contentHash();
    collectProject(project);
    collectProject(project, Place::History, QStringLiteral("step 1"));
    QCOMPARE(project.contentHash(), before);
}

void MediaReferencesTest::referenceLimitMakesItIncomplete()
{
    drift::Project project;
    for (int i = 0; i < 5; ++i)
        project.tracks()[0].clips.append(clipAt(QStringLiteral("c%1").arg(i), QStringLiteral("/m/%1.png").arg(i)));
    Limits limits;
    limits.maxReferences = 3;
    const Collection c = collectProject(project, Place::Current, QString(), limits);
    QVERIFY(!c.complete);
    QVERIFY(!c.incompleteReason.isEmpty());
    // An incomplete answer decides nothing: every candidate stays.
    const KeepDecision d = decideKeep({QStringLiteral("/m/4.png"), QStringLiteral("/m/unused.png")}, c);
    QVERIFY(!d.complete);
    QCOMPARE(d.keep.size(), 2);
}

void MediaReferencesTest::unreadableDocumentsAreIncomplete()
{
    QVERIFY(!collectDocument(QByteArray("{\"tracks\": [ \"/m/a.png\""), Place::Recovery, QStringLiteral("r")).complete);
    QVERIFY(!collectDocument(QByteArray("[1, 2]"), Place::Recovery, QStringLiteral("r")).complete);
    QVERIFY(!collectDocument(QJsonObject(), Place::Backup, QStringLiteral("b")).complete);

    Limits small;
    small.maxDocumentBytes = 8;
    QVERIFY(!collectDocument(QByteArray("{\"p\": \"/m/a.png\"}"), Place::Recovery, QStringLiteral("r"), small).complete);

    QByteArray deep = "{\"p\": \"/m/a.png\"}";
    for (int i = 0; i < 80; ++i)
        deep = "{\"x\": " + deep + "}";
    QVERIFY(!collectDocument(deep, Place::Recovery, QStringLiteral("r")).complete);
}

void MediaReferencesTest::documentsAndManifestsAreCollected()
{
    drift::Project project;
    drift::Clip clip = clipAt(QStringLiteral("c1"), QStringLiteral("/m/in-recovery.png"));
    clip.mask.mediaPath = QStringLiteral("/derived/m.mkv");
    project.tracks()[0].clips.append(clip);
    const QByteArray json = QJsonDocument(project.toJson()).toJson(QJsonDocument::Compact);
    const Collection recovery = collectDocument(json, Place::Recovery, QStringLiteral("autosave.json"));
    QVERIFY(recovery.complete);
    QVERIFY(recovery.mentions(QStringLiteral("/m/in-recovery.png")));
    QVERIFY(recovery.mentions(QStringLiteral("file:///m/in-recovery.png")));
    QCOMPARE(find(recovery, QStringLiteral("/m/in-recovery.png"))->place, Place::Recovery);

    const Collection backup = collectManifest({{QStringLiteral("/m/b.mp4"), QString(), false, false},
                                               {QStringLiteral("/derived/f.json"), QString(), true, false}},
                                              Place::Backup, QStringLiteral("p-1.drift"));
    QCOMPARE(find(backup, QStringLiteral("/m/b.mp4"))->kind, Kind::Source);
    QCOMPARE(find(backup, QStringLiteral("/derived/f.json"))->kind, Kind::Derived);
}

// ---- the guarded cleanup ----------------------------------------------------------------------

// Dafin: a downloaded .gltf has a folder of its own with its buffers and textures.
void MediaReferencesTest::cleanupKeepsFilesBesideAReferencedModel()
{
    QTemporaryDir tmp;
    const QString model = tmp.filePath(QStringLiteral("session/poly/chair/chair.gltf"));
    const QString texture = tmp.filePath(QStringLiteral("session/poly/chair/textures/wood.png"));
    const QString other = tmp.filePath(QStringLiteral("session/poly/table/table.gltf"));
    touch(model);
    touch(texture);
    touch(other);

    const Collection refs = collectManifest({{model, QString(), false, true}}, Place::SavedProject,
                                            QStringLiteral("p.drift"));
    session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(refs));
    QVERIFY(QFileInfo::exists(model));
    QVERIFY(QFileInfo::exists(texture));
    QVERIFY(!QFileInfo::exists(other));
}

void MediaReferencesTest::cleanupKeepsInactiveWorkspaceReference()
{
    QTemporaryDir tmp;
    const QString used = tmp.filePath(QStringLiteral("session/pexels/clip.mp4"));
    const QString unused = tmp.filePath(QStringLiteral("session/pexels/other.mp4"));
    touch(used);
    touch(unused);

    drift::Project project;
    project.ensureWorkspaces(QStringLiteral("Main timeline"));
    drift::TimelineWorkspace other;
    other.name = QStringLiteral("Timeline 2");
    other.tracks = {drift::Track{.type = drift::TrackType::Video, .clips = {clipAt(QStringLiteral("w1"), used)}}};
    project.addWorkspace(other);

    const session::CleanupReport report =
        session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(collectProject(project)));
    QVERIFY(QFile::exists(used));
    QVERIFY(!QFile::exists(unused));
    QCOMPARE(report.deleted, 1);
    QCOMPARE(report.kept, QStringList{used});
    QVERIFY(report.why.value(used).contains(QStringLiteral("workspace")));
}

void MediaReferencesTest::cleanupKeepsNestedSequenceReference()
{
    QTemporaryDir tmp;
    const QString used = tmp.filePath(QStringLiteral("session/lib/sticker.png"));
    touch(used);

    drift::Project project;
    project.addSequence(drift::TrackList{
        drift::Track{.type = drift::TrackType::Video, .clips = {clipAt(QStringLiteral("n1"), used)}}});

    const session::CleanupReport report =
        session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(collectProject(project)));
    QVERIFY(QFile::exists(used));
    QCOMPARE(report.deleted, 0);
    QVERIFY(report.why.value(used).contains(QStringLiteral("nested sequence")));
}

void MediaReferencesTest::cleanupKeepsRedoHistoryReference()
{
    QTemporaryDir tmp;
    const QString used = tmp.filePath(QStringLiteral("session/lib/redo.png"));
    touch(used);

    // After an undo: the open project no longer has the clip, the redo state still does.
    drift::Project current;
    drift::Project redoState = current;
    redoState.tracks()[0].clips.append(clipAt(QStringLiteral("r1"), used));
    Collection refs = collectProject(current);
    QVERIFY(!refs.mentions(used));
    refs.merge(collectProject(redoState, Place::History, QStringLiteral("step 1")));

    const session::CleanupReport report = session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(refs));
    QVERIFY(QFile::exists(used));
    QVERIFY(report.why.value(used).contains(QStringLiteral("history")));
}

void MediaReferencesTest::cleanupKeepsBackupAndRecoveryReferences()
{
    QTemporaryDir tmp;
    const QString inBackup = tmp.filePath(QStringLiteral("session/a/backup-only.mp4"));
    const QString inRecovery = tmp.filePath(QStringLiteral("session/a/recovery-only.mp4"));
    const QString unused = tmp.filePath(QStringLiteral("session/a/unused.mp4"));
    touch(inBackup);
    touch(inRecovery);
    touch(unused);

    drift::Project unsaved;
    unsaved.tracks()[0].clips.append(clipAt(QStringLiteral("c1"), inRecovery));
    Collection refs = collectProject(drift::Project());
    refs.merge(collectManifest({{inBackup, QString(), false, false}}, Place::Backup, QStringLiteral("p-1.drift")));
    refs.merge(collectDocument(QJsonDocument(unsaved.toJson()).toJson(), Place::Recovery,
                               QStringLiteral("autosave.json")));

    const session::CleanupReport report = session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(refs));
    QVERIFY(QFile::exists(inBackup));
    QVERIFY(QFile::exists(inRecovery));
    QVERIFY(!QFile::exists(unused));
    QVERIFY(report.why.value(inBackup).contains(QStringLiteral("backup")));
    QVERIFY(report.why.value(inRecovery).contains(QStringLiteral("recovery")));
}

void MediaReferencesTest::corruptEnvelopeDeletesNothing()
{
    QTemporaryDir tmp;
    const QString a = tmp.filePath(QStringLiteral("session/a/one.mp4"));
    const QString b = tmp.filePath(QStringLiteral("session/a/two.mp4"));
    touch(a);
    touch(b);

    Collection refs = collectProject(drift::Project());
    refs.merge(collectDocument(QByteArray("\x28\xb5\x2f\xfd garbage"), Place::Recovery, QStringLiteral("autosave.json")));
    QVERIFY(!refs.complete);

    const session::CleanupReport report = session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(refs));
    QVERIFY(QFile::exists(a));
    QVERIFY(QFile::exists(b));
    QCOMPARE(report.deleted, 0);
    QCOMPARE(report.kept.size(), 2);
    QVERIFY(!report.folderRemoved);
}

void MediaReferencesTest::noCheckDeletesNothing()
{
    QTemporaryDir tmp;
    const QString a = tmp.filePath(QStringLiteral("session/a/one.mp4"));
    touch(a);
    const session::CleanupReport report = session::cleanFolder(tmp.filePath(QStringLiteral("session")), {});
    QVERIFY(QFile::exists(a));
    QCOMPARE(report.deleted, 0);
    QVERIFY(!report.why.value(a).isEmpty());
}

void MediaReferencesTest::unusedFilesGo()
{
    QTemporaryDir tmp;
    const QString a = tmp.filePath(QStringLiteral("session/a/one.mp4"));
    const QString b = tmp.filePath(QStringLiteral("session/b/two.png"));
    touch(a);
    touch(b);
    const session::CleanupReport report = session::cleanFolder(tmp.filePath(QStringLiteral("session")),
                                                               checkFor(collectProject(drift::Project())));
    QCOMPARE(report.deleted, 2);
    QVERIFY(report.kept.isEmpty());
    QVERIFY(!QFile::exists(a));
    QVERIFY(!QFile::exists(b));
}

void MediaReferencesTest::filesBesideAUsedLottieStay()
{
    QTemporaryDir tmp;
    const QString doc = tmp.filePath(QStringLiteral("session/lottie/anim/anim.json"));
    const QString image = tmp.filePath(QStringLiteral("session/lottie/anim/images/img_0.png"));
    const QString elsewhere = tmp.filePath(QStringLiteral("session/lottie/other/x.json"));
    touch(doc);
    touch(image);
    touch(elsewhere);

    drift::Project project;
    project.tracks()[0].clips.append(clipAt(QStringLiteral("v1"), doc));
    session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(collectProject(project)));
    QVERIFY(QFile::exists(doc));
    QVERIFY(QFile::exists(image));
    QVERIFY(!QFile::exists(elsewhere));
}

void MediaReferencesTest::filesOutsideTheFolderAreNeverTouched()
{
    QTemporaryDir tmp;
    const QString imported = tmp.filePath(QStringLiteral("My Videos/holiday.mp4"));
    const QString download = tmp.filePath(QStringLiteral("session/a/download.mp4"));
    touch(imported);
    touch(download);
    session::cleanFolder(tmp.filePath(QStringLiteral("session")), checkFor(collectProject(drift::Project())));
    QVERIFY(QFile::exists(imported));
    QVERIFY(!QFile::exists(download));
}

QTEST_GUILESS_MAIN(MediaReferencesTest)
#include "tst_mediareferences.moc"
