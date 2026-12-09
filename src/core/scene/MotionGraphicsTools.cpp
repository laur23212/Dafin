#include "core/scene/MotionGraphicsTools.h"

#include <QJsonArray>
#include <QSet>

namespace drift::scene::mg::tools {

namespace {

QVariantMap fail(const QString &why)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), why}};
}

QVariantMap ok(QVariantMap m = {})
{
    m.insert(QStringLiteral("ok"), true);
    return m;
}

// Typed argument readers: false (and a sentence in *error) for a value of the wrong type.
bool str(const QVariantMap &a, const char *key, QString *out, QString *error, bool required = false)
{
    const QString k = QString::fromLatin1(key);
    if (!a.contains(k)) {
        if (required)
            *error = QStringLiteral("'%1' is required.").arg(k);
        return !required;
    }
    if (a.value(k).typeId() != QMetaType::QString) {
        *error = QStringLiteral("'%1' must be text.").arg(k);
        return false;
    }
    *out = a.value(k).toString();
    return true;
}

bool num(const QVariantMap &a, const char *key, double *out, QString *error)
{
    const QString k = QString::fromLatin1(key);
    if (!a.contains(k))
        return true;
    const QVariant v = a.value(k);
    const int t = v.typeId();
    if (t != QMetaType::Double && t != QMetaType::Int && t != QMetaType::LongLong && t != QMetaType::Float) {
        *error = QStringLiteral("'%1' must be a number.").arg(k);
        return false;
    }
    *out = v.toDouble();
    return true;
}

bool flag(const QVariantMap &a, const char *key, bool *out, QString *error)
{
    const QString k = QString::fromLatin1(key);
    if (!a.contains(k))
        return true;
    if (a.value(k).typeId() != QMetaType::Bool) {
        *error = QStringLiteral("'%1' must be true or false.").arg(k);
        return false;
    }
    *out = a.value(k).toBool();
    return true;
}

QVariantMap noSession()
{
    return fail(QStringLiteral("No graphic is open. Open one in Motion Graphics first (create_motion_graphic or open_in_workspace)."));
}

QVariantMap createGraphic(Host &host, const QVariantMap &a)
{
    QString preset, aspect = QStringLiteral("16:9"), name, error;
    double duration = 6.0;
    if (!str(a, "preset", &preset, &error) || !num(a, "duration", &duration, &error) || !str(a, "aspect", &aspect, &error)
        || !str(a, "name", &name, &error))
        return fail(error);
    const Outcome o = newGraphic(preset, duration, aspect, name);
    if (!o.ok)
        return fail(o.error);
    host.openSession(o.doc, {});
    return ok({{QStringLiteral("name"), o.doc.value(QStringLiteral("label")).toString()},
               {QStringLiteral("preset"), o.info.value(QStringLiteral("preset")).toString()}});
}

QVariantMap openClip(Host &host, const QVariantMap &a)
{
    QString clip, error;
    if (!str(a, "clip", &clip, &error, true))
        return fail(error);
    const std::optional<ClipDoc> cd = host.clipDocument(clip);
    if (!cd)
        return fail(QStringLiteral("There is no Scene clip '%1' on the timeline.").arg(clip));
    const Outcome o = openForEditing(cd->doc, cd->params);
    if (!o.ok)
        return fail(o.error);
    host.openSession(o.doc, clip);
    return ok({{QStringLiteral("clip"), clip}});
}

QVariantMap pin(Host &host, const QVariantMap &a)
{
    QString path, label, error;
    bool unpin = false;
    double index = -1;
    if (!str(a, "path", &path, &error, true) || !str(a, "label", &label, &error) || !flag(a, "unpin", &unpin, &error)
        || !num(a, "index", &index, &error))
        return fail(error);
    if (!host.sessionOpen())
        return noSession();
    const QJsonObject doc = host.sessionDocument();
    Outcome o;
    if (unpin) {
        o = unpinProperty(doc, path);
    } else {
        bool already = false;
        for (const QJsonValue &c : controls(doc))
            already = already || c.toObject().value(QStringLiteral("path")).toString() == path;
        o = already ? editControl(doc, path, label, int(index)) : pinProperty(doc, path, label);
        if (o.ok && !already && index >= 0)
            o = editControl(o.doc, path, {}, int(index));
    }
    if (!o.ok)
        return fail(o.error);
    host.setSessionDocument(o.doc, unpin ? QStringLiteral("Control unpinned") : QStringLiteral("Control pinned"));
    return ok({{QStringLiteral("id"), o.info.value(QStringLiteral("id")).toString()},
               {QStringLiteral("controls"), controls(o.doc).toVariantList()}});
}

QVariantMap addLayerTool(Host &host, const QVariantMap &a)
{
    QString kind, text, path, error;
    if (!str(a, "kind", &kind, &error, true) || !str(a, "text", &text, &error) || !str(a, "path", &path, &error))
        return fail(error);
    if (!host.sessionOpen())
        return noSession();
    Outcome o;
    if (kind == QLatin1String("image")) {
        if (path.isEmpty())
            return fail(QStringLiteral("'path' is required for an image layer (an absolute path to a PNG, JPEG or WebP)."));
        const Host::EncodedImage img = host.loadImage(path);
        if (!img.error.isEmpty())
            return fail(img.error);
        o = addImageLayer(host.sessionDocument(), img.dataUri, img.width, img.height);
    } else {
        o = addLayer(host.sessionDocument(), kind, text);
    }
    if (!o.ok)
        return fail(o.error);
    host.setSessionDocument(o.doc, kind == QLatin1String("text") ? QStringLiteral("Text layer added") : kind == QLatin1String("image") ? QStringLiteral("Image layer added") : QStringLiteral("Shape layer added"));
    return ok({{QStringLiteral("id"), o.info.value(QStringLiteral("id")).toString()}});
}

QVariantMap saveToMedia(Host &host, const QVariantMap &a)
{
    QString name, error;
    bool asNew = false;
    if (!str(a, "name", &name, &error) || !flag(a, "as_new", &asNew, &error))
        return fail(error);
    if (!host.sessionOpen())
        return noSession();
    const QJsonObject doc = host.sessionDocument();
    const QJsonObject info = assetInfo(doc);
    const QString assetId = asNew ? QString() : info.value(QStringLiteral("assetId")).toString();
    if (name.trimmed().isEmpty())
        name = info.value(QStringLiteral("name")).toString();
    const Outcome compiled = compile(doc);
    if (!compiled.ok)
        return fail(compiled.error);
    const Thumbnails th = host.renderThumbnails(compiled.doc);
    const std::optional<AssetEntry> e = host.library().save(doc, name, assetId, th.thumbPng, th.previewPng, &error);
    if (!e)
        return fail(error);
    host.setSessionDocument(withAsset(doc, e->id, e->revision, e->name), QStringLiteral("Saved to Media"));
    QVariantMap out = e->toJson().toVariantMap();
    out.insert(QStringLiteral("assetId"), e->id);
    out.insert(QStringLiteral("uses"), countUses(host, e->id));
    out.insert(QStringLiteral("justSaved"), true);
    out.insert(QStringLiteral("previewFrames"), th.previewFrames);
    return ok(out);
}

QVariantMap insert(Host &host, const QVariantMap &a)
{
    QString asset, error;
    double time = -1.0, track = -1.0;
    if (!str(a, "asset", &asset, &error, true) || !num(a, "time", &time, &error) || !num(a, "track", &track, &error))
        return fail(error);
    const std::optional<QJsonObject> doc = host.library().load(asset, &error);
    if (!doc)
        return fail(error);
    const QString clip = host.addSceneClip(*doc, {}, time, int(track), &error);
    if (clip.isEmpty())
        return fail(error.isEmpty() ? QStringLiteral("The graphic could not be placed on the timeline.") : error);
    return ok({{QStringLiteral("clip"), clip}});
}

QVariantMap updateUses(Host &host, const QVariantMap &a)
{
    QString asset, error;
    if (!str(a, "asset", &asset, &error, true))
        return fail(error);
    const std::optional<QJsonObject> doc = host.library().load(asset, &error);
    if (!doc)
        return fail(error);
    QList<Host::ClipChange> changes;
    for (const QString &id : host.sceneClipIds()) {
        const std::optional<ClipDoc> cd = host.clipDocument(id);
        if (!cd || !isInstanceOf(cd->doc, asset))
            continue;
        const InstanceUpdate u = updateInstance(*doc, cd->params);
        if (u.doc == cd->doc && u.params == cd->params)
            continue;
        changes.append({id, u.doc, u.params});
    }
    const int updated = changes.isEmpty() ? 0 : host.replaceSceneClips(changes, QStringLiteral("Motion graphic updated"));
    return ok({{QStringLiteral("updated"), updated}, {QStringLiteral("uses"), countUses(host, asset)}});
}

QVariantMap describe(Host &host)
{
    QVariantMap out{{QStringLiteral("open"), host.sessionOpen()},
                    {QStringLiteral("presets"), starterPresets().toVariantList()},
                    {QStringLiteral("aspects"), aspectChoices().toVariantList()}};
    QVariantList assets;
    for (const AssetEntry &e : host.library().list())
        assets.append(e.toJson().toVariantMap());
    out.insert(QStringLiteral("media"), assets);
    if (host.sessionOpen()) {
        const QJsonObject doc = host.sessionDocument();
        const QJsonObject info = assetInfo(doc);
        out.insert(QStringLiteral("name"), info.value(QStringLiteral("name")).toString());
        out.insert(QStringLiteral("assetId"), info.value(QStringLiteral("assetId")).toString());
        out.insert(QStringLiteral("originClip"), host.sessionOriginClip());
        out.insert(QStringLiteral("duration"), doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble());
        out.insert(QStringLiteral("canvas"), doc.value(QStringLiteral("canvas")).toObject().toVariantMap());
        out.insert(QStringLiteral("controls"), controls(doc).toVariantList());
        out.insert(QStringLiteral("pinnable"), pinnableProperties(doc).toVariantList());
        out.insert(QStringLiteral("keyCurves"), keyCurves(doc).toVariantList());
    }
    return ok(out);
}

} // namespace

QStringList toolNames()
{
    return {QStringLiteral("create_motion_graphic"), QStringLiteral("open_in_workspace"), QStringLiteral("pin_property"),
            QStringLiteral("save_to_media"),         QStringLiteral("insert_motion_graphic"), QStringLiteral("update_asset_instances"),
            QStringLiteral("add_motion_graphic_layer"), QStringLiteral("describe_motion_graphic")};
}

QVariantMap run(Host &host, const QString &tool, const QVariantMap &args)
{
    if (tool == QLatin1String("create_motion_graphic"))
        return createGraphic(host, args);
    if (tool == QLatin1String("open_in_workspace"))
        return openClip(host, args);
    if (tool == QLatin1String("pin_property"))
        return pin(host, args);
    if (tool == QLatin1String("save_to_media"))
        return saveToMedia(host, args);
    if (tool == QLatin1String("insert_motion_graphic"))
        return insert(host, args);
    if (tool == QLatin1String("update_asset_instances"))
        return updateUses(host, args);
    if (tool == QLatin1String("add_motion_graphic_layer"))
        return addLayerTool(host, args);
    if (tool == QLatin1String("describe_motion_graphic"))
        return describe(host);
    return fail(QStringLiteral("'%1' is not a Motion Graphics tool.").arg(tool));
}

int countUses(const Host &host, const QString &assetId)
{
    int n = 0;
    for (const QString &id : host.sceneClipIds())
        if (const std::optional<ClipDoc> cd = host.clipDocument(id); cd && isInstanceOf(cd->doc, assetId))
            ++n;
    return n;
}

QVariantMap applyToClip(Host &host)
{
    if (!host.sessionOpen())
        return noSession();
    const QString origin = host.sessionOriginClip();
    if (origin.isEmpty())
        return fail(QStringLiteral("This graphic is not on the timeline yet. Save it to Media, then drag it onto the timeline."));
    const std::optional<ClipDoc> cd = host.clipDocument(origin);
    if (!cd)
        return fail(QStringLiteral("The clip this graphic came from is no longer on the timeline. Save it to Media instead."));
    const QJsonObject doc = host.sessionDocument();
    const Outcome c = compile(doc);
    if (!c.ok)
        return fail(c.error);
    QSet<QString> controlIds;
    for (const QJsonValue &v : controls(doc))
        controlIds.insert(v.toObject().value(QStringLiteral("id")).toString());
    QJsonObject params;
    for (auto it = cd->params.begin(); it != cd->params.end(); ++it)
        if (!controlIds.contains(it.key()))
            params.insert(it.key(), it.value());
    if (!host.replaceSceneClip(origin, c.doc, params, QStringLiteral("Motion graphic edited")))
        return fail(QStringLiteral("The clip could not be updated."));
    return ok({{QStringLiteral("clip"), origin}});
}

} // namespace drift::scene::mg::tools
