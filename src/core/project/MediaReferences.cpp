#include "core/project/MediaReferences.h"

#include "core/project/Project.h"
#include "core/project/Transcript.h"
#include "core/project/clip/Clip.h"
#include "core/project/media/ImageSequence.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QUrl>

#include <utility>

namespace drift::refs {

namespace {

QString joinWhere(const QString &label, const QString &sub)
{
    if (label.isEmpty())
        return sub;
    if (sub.isEmpty())
        return label;
    return label + QStringLiteral(" · ") + sub;
}

// Appends while under the limit; once over it the collection is incomplete and stays that way.
class Sink
{
public:
    Sink(Collection *out, const Limits &limits)
        : m_out(out)
        , m_limits(limits)
    {
    }
    bool full() const { return !m_out->complete; }
    void add(const QString &path, Place place, const QString &where, Kind kind)
    {
        if (path.isEmpty() || full())
            return;
        if (m_out->references.size() >= m_limits.maxReferences) {
            m_out->markIncomplete(QStringLiteral("more than %1 media references").arg(m_limits.maxReferences));
            return;
        }
        m_out->references.append({path, place, where, kind});
    }

private:
    Collection *m_out;
    const Limits &m_limits;
};

bool isModelFile(const QString &path)
{
    static const QStringList kModel = {QStringLiteral("glb"), QStringLiteral("gltf"), QStringLiteral("obj"),
                                       QStringLiteral("fbx"), QStringLiteral("vrm")};
    return kModel.contains(QFileInfo(path).suffix().toLower());
}

bool looksLikePath(const QString &value)
{
    if (value.size() < 2 || value.size() > 4096)
        return false;
    if (value.startsWith(QLatin1String("data:")) || value.contains(QLatin1Char('\n')))
        return false;
    return value.contains(QLatin1Char('/')) || value.contains(QLatin1Char('\\'));
}

// What a document string is, by the key it sits under. Unknown keys count as source media.
Kind kindForKey(const QString &key)
{
    const QString k = key.toLower();
    if (k.contains(QLatin1String("thumbnail")) || k.contains(QLatin1String("filmstrip"))
        || k.contains(QLatin1String("waveform")) || k.contains(QLatin1String("cache")))
        return Kind::Cache;
    if (k.contains(QLatin1String("mask")) || k.contains(QLatin1String("matte"))
        || k.contains(QLatin1String("facetrack")) || k.contains(QLatin1String("depth"))
        || k.contains(QLatin1String("stabiliz")))
        return Kind::Derived;
    if (k.contains(QLatin1String("template")) || k.contains(QLatin1String("mogrt")))
        return Kind::Template;
    if (k.contains(QLatin1String("model")))
        return Kind::Model;
    return Kind::Source;
}

void walkJson(const QJsonValue &value, const QString &key, int depth, Place place, const QString &where,
              const Limits &limits, Collection *out, Sink &sink)
{
    if (sink.full())
        return;
    if (depth > limits.maxDepth) {
        out->markIncomplete(QStringLiteral("document nested deeper than %1 levels").arg(limits.maxDepth));
        return;
    }
    if (value.isString()) {
        const QString text = value.toString();
        if (looksLikePath(text))
            sink.add(text, place, where, isModelFile(text) ? Kind::Model : kindForKey(key));
    } else if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (const QJsonValue &item : array)
            walkJson(item, key, depth + 1, place, where, limits, out, sink);
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            // Older undo states travel inside the document; name them so a listing can tell.
            const QString subWhere = it.key() == QLatin1String("undoHistory")
                                         ? joinWhere(where, QStringLiteral("undo history"))
                                         : where;
            walkJson(it.value(), it.key(), depth + 1, place, subWhere, limits, out, sink);
        }
    }
}

void walkClip(const Clip &clip, Place place, const QString &where, Sink &sink)
{
    if (!clip.emoji.isEmpty()) {
        sink.add(clip.path, place, where, Kind::Cache); // re-rendered from the glyphs on load
    } else {
        sink.add(clip.path, place, where, clip.type == ClipType::Model3d ? Kind::Model : Kind::Source);
    }
    for (const Model3dObject &object : clip.model3d.objects) // Dafin: 3D scene clip objects
        sink.add(object.path, place, where, Kind::Model);
    for (const Model3dAnimationRef &animation : clip.model3d.animations) { // Dafin: animations from files
        if (animation.isImported())
            sink.add(animation.file, place, where, Kind::Model);
    }
    sink.add(clip.thumbnailPath, place, where, Kind::Cache);
    sink.add(clip.filmstripPath, place, where, Kind::Cache);
    sink.add(clip.mogrt.templatePath, place, where, Kind::Template);
    sink.add(clip.mask.mediaPath, place, where, Kind::Derived);
    sink.add(clip.mask.mediaFgrPath, place, where, Kind::Derived);
    // Dafin: a brush mask's recorded strokes (stroke order and starting matte).
    sink.add(clip.mask.brushOrderPath, place, where, Kind::Derived);
    sink.add(clip.mask.brushBasePath, place, where, Kind::Derived);
    for (const QString &patch : clip.mask.mediaPatches)
        sink.add(patch, place, where, Kind::Derived);
    sink.add(clip.faceTrackPath, place, where, Kind::Derived);
    sink.add(clip.depthPath, place, where, Kind::Derived);
    sink.add(clip.legacyStabilizePath, place, where, Kind::Derived);
    for (auto it = clip.vector.slotValues.constBegin(); it != clip.vector.slotValues.constEnd(); ++it) {
        if (it->type == VectorSlotValue::Type::Image)
            sink.add(it->image, place, where, Kind::Source);
    }
    for (const TextShadingLayer &layer : clip.textStyle.layers)
        sink.add(layer.paint.texture.path, place, where, Kind::Source);
    for (const TextShadingLayer &layer : clip.shapeStyle.layers)
        sink.add(layer.paint.texture.path, place, where, Kind::Source);
    // File parameters (3D models, LUT files) without needing the effect catalog: any string
    // value shaped like a path counts. Wide on purpose.
    const auto effectFiles = [&](const QList<Effect> &effects) {
        for (const Effect &effect : effects) {
            for (auto it = effect.parameters.constBegin(); it != effect.parameters.constEnd(); ++it) {
                const QString value = it.value().toString();
                if (looksLikePath(value))
                    sink.add(value, place, where, isModelFile(value) ? Kind::Model : Kind::Source);
            }
        }
    };
    effectFiles(clip.effects);
    effectFiles(clip.audioEffects);
}

} // namespace

QString placeName(Place place)
{
    switch (place) {
    case Place::Current: return QStringLiteral("current timeline");
    case Place::Workspace: return QStringLiteral("workspace");
    case Place::Sequence: return QStringLiteral("nested sequence");
    case Place::History: return QStringLiteral("undo/redo history");
    case Place::PendingSave: return QStringLiteral("pending save");
    case Place::SavedProject: return QStringLiteral("saved project");
    case Place::Backup: return QStringLiteral("backup");
    case Place::Recovery: return QStringLiteral("recovery file");
    }
    return {};
}

QString kindName(Kind kind)
{
    switch (kind) {
    case Kind::Source: return QStringLiteral("source");
    case Kind::Model: return QStringLiteral("model");
    case Kind::Template: return QStringLiteral("template");
    case Kind::Derived: return QStringLiteral("derived");
    case Kind::Cache: return QStringLiteral("cache");
    }
    return {};
}

void Collection::markIncomplete(const QString &reason)
{
    if (complete)
        incompleteReason = reason;
    complete = false;
}

void Collection::merge(const Collection &other)
{
    references.append(other.references);
    if (!other.complete)
        markIncomplete(other.incompleteReason);
}

QString normalizedPath(const QString &path)
{
    QString p = path.trimmed();
    if (p.isEmpty())
        return {};
    if (p.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        p = QUrl(p).toLocalFile();
        if (p.isEmpty())
            return {};
    } else if (p.contains(QLatin1String("://"))) {
        return {}; // remote or content:// — not a file a cleanup could delete
    }
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    p = QDir::cleanPath(p);
#ifdef Q_OS_WIN
    p = p.toLower();
#endif
    return p;
}

bool Collection::mentions(const QString &path) const
{
    const QString key = normalizedPath(path);
    if (key.isEmpty())
        return false;
    for (const Reference &reference : references) {
        if (normalizedPath(reference.path) == key)
            return true;
    }
    return false;
}

Collection collectProject(const Project &project, Place place, const QString &label, const Limits &limits)
{
    Collection out;
    Sink sink(&out, limits);
    const auto tag = [&](Place sub, const QString &subWhere) -> std::pair<Place, QString> {
        if (place == Place::Current)
            return {sub, subWhere};
        return {place, joinWhere(label, subWhere)};
    };

    {
        const auto [p, where] = tag(Place::Current, QStringLiteral("media bin"));
        for (const QString &id : project.assetOrder()) {
            const MediaAsset *asset = project.asset(id);
            if (!asset)
                continue;
            sink.add(asset->path, p, where, isModelFile(asset->path) ? Kind::Model : Kind::Source);
            sink.add(asset->sourceUri, p, where, Kind::Source);
            sink.add(asset->thumbnailPath, p, where, Kind::Cache);
            sink.add(asset->filmstripPath, p, where, Kind::Cache);
        }
        for (auto it = project.transcripts().constBegin(); it != project.transcripts().constEnd(); ++it) {
            if (it.value())
                sink.add(it.value()->source.path, p, joinWhere(where, QStringLiteral("transcript")), Kind::Source);
        }
    }

    const auto walkTracks = [&](const QList<Track> &tracks, Place sub, const QString &subWhere) {
        const auto [p, where] = tag(sub, subWhere);
        for (const Track &track : tracks) {
            for (const Clip &clip : track.clips)
                walkClip(clip, p, where, sink);
        }
    };

    QString openWorkspace = QStringLiteral("main timeline");
    for (const TimelineWorkspace &workspace : project.workspaces()) {
        if (workspace.id == project.activeWorkspaceId() && !workspace.name.isEmpty())
            openWorkspace = workspace.name;
    }
    const QString activeSequence = project.activeSequenceId();
    if (activeSequence.isEmpty()) {
        walkTracks(project.tracks(), Place::Current, openWorkspace);
    } else {
        walkTracks(project.tracks(), Place::Sequence, activeSequence);
        walkTracks(project.rootTracks(), Place::Current, openWorkspace);
    }
    for (const QString &id : project.sequenceIds()) {
        if (id != activeSequence)
            walkTracks(project.sequenceTracks(id), Place::Sequence, id);
    }
    for (const TimelineWorkspace &workspace : project.workspaces()) {
        if (workspace.id != project.activeWorkspaceId())
            walkTracks(static_cast<const QList<Track> &>(workspace.tracks), Place::Workspace,
                       workspace.name.isEmpty() ? workspace.id : workspace.name);
    }
    return out;
}

Collection collectDocument(const QJsonObject &document, Place place, const QString &label, const Limits &limits)
{
    Collection out;
    if (document.isEmpty()) {
        out.markIncomplete(QStringLiteral("empty project document: %1").arg(label));
        return out;
    }
    Sink sink(&out, limits);
    walkJson(document, QString(), 0, place, label, limits, &out, sink);
    return out;
}

Collection collectDocument(const QByteArray &json, Place place, const QString &label, const Limits &limits)
{
    Collection out;
    if (json.size() > limits.maxDocumentBytes) {
        out.markIncomplete(QStringLiteral("document larger than the limit: %1").arg(label));
        return out;
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        out.markIncomplete(QStringLiteral("unreadable project document: %1").arg(label));
        return out;
    }
    return collectDocument(document.object(), place, label, limits);
}

Collection collectManifest(const QList<ManifestEntry> &media, Place place, const QString &label,
                           const Limits &limits)
{
    Collection out;
    Sink sink(&out, limits);
    for (const ManifestEntry &entry : media) {
        const Kind kind = entry.model ? Kind::Model : entry.derived ? Kind::Derived : Kind::Source;
        sink.add(entry.path, place, label, kind);
        sink.add(entry.resourceOf, place, label, Kind::Source);
    }
    return out;
}

KeepDecision decideKeep(const QStringList &candidates, const Collection &references)
{
    KeepDecision decision;
    if (!references.complete) {
        decision.reason = references.incompleteReason.isEmpty() ? QStringLiteral("references could not all be read")
                                                                : references.incompleteReason;
        for (const QString &candidate : candidates) {
            decision.keep.insert(candidate);
            decision.why.insert(candidate, decision.reason);
        }
        return decision;
    }
    decision.complete = true;

    QHash<QString, const Reference *> named;
    QList<std::pair<QString, const Reference *>> folders; // "dir/" a document loads files from
    for (const Reference &reference : references.references) {
        const QString key = normalizedPath(reference.path);
        if (key.isEmpty())
            continue;
        if (!named.contains(key))
            named.insert(key, &reference);
        const QString suffix = QFileInfo(key).suffix().toLower();
        // A downloaded .gltf/.obj/.fbx sits in a folder named after it, with its textures.
        const bool ownFolderModel = (suffix == QLatin1String("gltf") || suffix == QLatin1String("obj")
                                     || suffix == QLatin1String("fbx"))
                                    && QFileInfo(QFileInfo(key).path()).fileName() == QFileInfo(key).completeBaseName();
        if (ownFolderModel || suffix == QLatin1String("json") || suffix == QLatin1String("svg")
            || suffix == QLatin1String("lottie")) {
            folders.append({QFileInfo(key).path() + QLatin1Char('/'), &reference});
        } else if (const auto sequence = parseImageSequencePath(reference.path)) {
            const QString pattern = normalizedPath(sequence->pattern);
            if (!pattern.isEmpty())
                folders.append({QFileInfo(pattern).path() + QLatin1Char('/'), &reference});
        }
    }

    const auto describe = [](const Reference &reference) {
        return reference.where.isEmpty() ? placeName(reference.place)
                                         : placeName(reference.place) + QStringLiteral(" (") + reference.where
                                               + QLatin1Char(')');
    };
    for (const QString &candidate : candidates) {
        const QString key = normalizedPath(candidate);
        if (key.isEmpty())
            continue;
        if (const auto it = named.constFind(key); it != named.constEnd()) {
            decision.keep.insert(candidate);
            decision.why.insert(candidate, QStringLiteral("used in ") + describe(*it.value()));
            continue;
        }
        for (const auto &[prefix, reference] : std::as_const(folders)) {
            if (key.startsWith(prefix)) {
                decision.keep.insert(candidate);
                decision.why.insert(candidate, QStringLiteral("beside %1, used in %2")
                                                   .arg(QFileInfo(reference->path).fileName(), describe(*reference)));
                break;
            }
        }
    }
    return decision;
}

} // namespace drift::refs
