// Dafin: the installed AI features for agents — restore and upscale, vocal / music separation,
// smart short clips, media auto-tagging and AI Fill — on top of the controllers behind the AI menu
// (RestoreController, VocalRemoverController, ShortClipsController, MediaTaggingController) and
// AppController's AI Fill. Everything runs on this computer.
//
// Each feature needs an add-on model; an op that finds it missing answers model_missing with the
// add-on id for install_addon. The long runs work as the rest of the toolbox: wait (seconds) blocks
// until the run ends, wait:0 returns at once, ai_feature_status reports progress and
// cancel_ai_feature stops one. Restore runs are JobRegistry jobs, so get_job / cancel_job work too.

#include "app/mcp/tools/McpDispatcher.h"

#include "app/bin/AssetLibrary.h"
#include "app/editor/AppController.h"
#include "app/jobs/ai/AiToolsController.h"
#include "app/jobs/ai/MediaTaggingController.h"
#include "app/jobs/ai/ShortClipsController.h"
#include "app/jobs/ai/VocalRemoverController.h"
#include "app/jobs/audio/AccentController.h"
#include "app/jobs/vision/RestoreController.h"
#include "app/mcp/McpController.h"
#include "app/mcp/protocol/McpJson.h"
#include "app/mcp/tools/McpAsyncWait.h"
#include "core/project/Project.h"

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QSet>

#include <utility>

namespace drift::mcp {

namespace {

const QSet<QString> &aiFeatureOps()
{
    static const QSet<QString> k = {
        QStringLiteral("list_restore_models"), QStringLiteral("restore_clip"),
        QStringLiteral("separate_stems"),      QStringLiteral("find_highlights"),
        QStringLiteral("make_short_clips"),    QStringLiteral("tag_media"),
        QStringLiteral("list_media_tags"),     QStringLiteral("remove_media_tags"),
        QStringLiteral("ai_fill"),             QStringLiteral("ai_fill_versions"),
        QStringLiteral("switch_ai_fill_version"), QStringLiteral("ai_feature_status"),
        QStringLiteral("cancel_ai_feature"),   QStringLiteral("list_accents"),
        QStringLiteral("improve_accent"),
    };
    return k;
}

int waitSeconds(const QJsonObject &args, int fallback)
{
    const QJsonValue v = args.value(QStringLiteral("wait"));
    return qBound(0, v.isDouble() ? int(v.toDouble()) : fallback, 3600);
}

QJsonObject modelMissing(const QString &what, const QStringList &addons)
{
    QJsonObject out = err("model_missing", QStringLiteral("%1 needs the %2 add-on: install_addon({id:\"%3\"}), then try again")
                                               .arg(what, addons.join(QStringLiteral(" / ")), addons.value(0)));
    out.insert(QStringLiteral("addons"), QJsonArray::fromStringList(addons));
    return out;
}

QSet<QString> clipIds(const drift::Project &project)
{
    QSet<QString> ids;
    for (const drift::Track &track : project.tracks()) {
        for (const drift::Clip &clip : track.clips)
            ids.insert(clip.id);
    }
    return ids;
}

QJsonArray toArray(const QVariantList &list)
{
    return QJsonArray::fromVariantList(list);
}

} // namespace

QJsonObject McpDispatcher::opAiFeatures(const QString &tool, const QJsonObject &args)
{
    if (!aiFeatureOps().contains(tool))
        return err("unknown_op", tool);
    MessageCapture message(m_controller);
    const auto failed = [&](const QString &fallback) {
        return err("failed", message.text().isEmpty() ? fallback : message.text());
    };
    RestoreController *restore = m_controller->restore();
    VocalRemoverController *vocals = m_controller->vocals();
    AccentController *accent = m_controller->accent();
    AiToolsController *aiTools = m_controller->ai();
    ShortClipsController *shorts = aiTools ? aiTools->shorts() : nullptr;
    MediaTaggingController *tagging = aiTools ? aiTools->tagging() : nullptr;

    // An asset reference (index, id or name) to its id; empty when unknown.
    const auto assetId = [&](const QJsonValue &ref) {
        const int index = resolveAsset(ref);
        AssetLibrary *lib = m_controller->assetLibrary();
        return index >= 0 && lib ? lib->assetAt(index).value(QStringLiteral("id")).toString() : QString();
    };
    const auto shortsState = [&]() {
        QJsonObject out{{QStringLiteral("busy"), shorts->busy()},
                        {QStringLiteral("analyzing"), shorts->analyzing()},
                        {QStringLiteral("creating"), shorts->creating()},
                        {QStringLiteral("progress"), shorts->progress()},
                        {QStringLiteral("status"), shorts->status()},
                        {QStringLiteral("source"), shorts->resultName()},
                        {QStringLiteral("fromSpeech"), shorts->resultFromSpeech()},
                        {QStringLiteral("length"), shorts->targetSeconds()},
                        {QStringLiteral("captions"), shorts->captions()}};
        QJsonArray segments;
        for (const QVariant &v : shorts->segments()) {
            QJsonObject row = QJsonObject::fromVariantMap(v.toMap());
            row.remove(QStringLiteral("lengthLabel"));
            segments.append(row);
        }
        out.insert(QStringLiteral("segments"), segments);
        out.insert(QStringLiteral("created"), toArray(shorts->created()));
        return out;
    };

    // ---- status and cancel across the features -------------------------------------------------
    if (tool == QLatin1String("ai_feature_status")) {
        QJsonObject out;
        if (vocals) {
            out.insert(QStringLiteral("stems"), QJsonObject{{QStringLiteral("running"), vocals->running()},
                                                            {QStringLiteral("progress"), vocals->progress()},
                                                            {QStringLiteral("status"), vocals->status()},
                                                            {QStringLiteral("modelReady"), vocals->modelReady()}});
        }
        if (accent) {
            out.insert(QStringLiteral("accent"), QJsonObject{{QStringLiteral("running"), accent->running()},
                                                             {QStringLiteral("progress"), accent->progress()},
                                                             {QStringLiteral("status"), accent->status()},
                                                             {QStringLiteral("message"), accent->message()}});
        }
        if (shorts) {
            QJsonObject h = shortsState();
            if (!args.value(QStringLiteral("segments")).toBool(false))
                h.remove(QStringLiteral("segments"));
            h.insert(QStringLiteral("count"), shorts->segments().size());
            out.insert(QStringLiteral("highlights"), h);
        }
        if (tagging) {
            tagging->refreshModels();
            out.insert(QStringLiteral("tagging"), QJsonObject{{QStringLiteral("running"), tagging->running()},
                                                              {QStringLiteral("progress"), tagging->progress()},
                                                              {QStringLiteral("status"), tagging->status()},
                                                              {QStringLiteral("untagged"), tagging->untaggedCount()},
                                                              {QStringLiteral("canSee"), tagging->canSee()},
                                                              {QStringLiteral("canHear"), tagging->canHear()}});
        }
        if (restore)
            out.insert(QStringLiteral("restoreModels"), int(restore->models().size()));
        out.insert(QStringLiteral("restore"), QStringLiteral("each restore_clip run is a job: get_job({id})"));
        return ok(out);
    }
    if (tool == QLatin1String("cancel_ai_feature")) {
        const QString feature = args.value(QStringLiteral("feature")).toString();
        if (feature == QLatin1String("stems") && vocals) {
            const bool was = vocals->running();
            vocals->cancel();
            return ok({{QStringLiteral("cancelled"), was}});
        }
        if (feature == QLatin1String("accent") && accent) {
            const bool was = accent->running();
            accent->cancel();
            return ok({{QStringLiteral("cancelled"), was}});
        }
        if (feature == QLatin1String("highlights") && shorts) {
            const bool was = shorts->busy();
            shorts->cancel();
            return ok({{QStringLiteral("cancelled"), was}});
        }
        if (feature == QLatin1String("tagging") && tagging) {
            const bool was = tagging->running();
            tagging->cancel();
            return ok({{QStringLiteral("cancelled"), was}});
        }
        if (feature == QLatin1String("restore") && restore) {
            QString target = args.contains(QStringLiteral("asset")) ? assetId(args.value(QStringLiteral("asset"))) : QString();
            if (target.isEmpty()) {
                const ClipRef ref = resolveClip(args);
                if (!ref.valid())
                    return err("bad_args", QStringLiteral("restore needs the clip or asset that is being restored"));
                target = ref.id;
            }
            const bool was = restore->job(target).value(QStringLiteral("active")).toBool();
            restore->cancel(target);
            return ok({{QStringLiteral("cancelled"), was}});
        }
        return err("bad_args", QStringLiteral("feature is stems, accent, highlights, tagging or restore"));
    }

    // ---- restore and upscale -------------------------------------------------------------------
    if (tool == QLatin1String("list_restore_models") || tool == QLatin1String("restore_clip")) {
        if (!restore)
            return err("unsupported", QStringLiteral("Restore is not available in this build"));
        const QVariantList models = restore->models();
        if (tool == QLatin1String("list_restore_models")) {
            return ok({{QStringLiteral("models"), toArray(models)},
                       {QStringLiteral("speed"), QJsonObject::fromVariantMap(restore->speed())},
                       {QStringLiteral("addon"), QStringLiteral("restore.models")}});
        }
        if (models.isEmpty())
            return modelMissing(QStringLiteral("Restore"), {QStringLiteral("restore.models")});
        QString target;
        if (args.contains(QStringLiteral("asset"))) {
            target = assetId(args.value(QStringLiteral("asset")));
            if (target.isEmpty())
                return err("not_found", QStringLiteral("Unknown asset"));
        } else {
            const ClipRef ref = resolveClip(args);
            if (!ref.valid())
                return clipRefError(args);
            target = ref.id;
        }
        const QString decompress = args.value(QStringLiteral("decompress")).toString().trimmed();
        const QString upscale = args.value(QStringLiteral("upscale")).toString().trimmed();
        if (decompress.isEmpty() && upscale.isEmpty())
            return err("bad_args", QStringLiteral("Pass decompress and/or upscale: model ids from list_restore_models"));
        for (const auto &[id, task] : {std::pair{decompress, QStringLiteral("decompress")}, std::pair{upscale, QStringLiteral("upscale")}}) {
            if (id.isEmpty())
                continue;
            bool found = false;
            for (const QVariant &m : models) {
                const QVariantMap row = m.toMap();
                found = found || (row.value(QStringLiteral("id")).toString() == id
                                  && row.value(QStringLiteral("task")).toString() == task);
            }
            if (!found)
                return err("not_found", QStringLiteral("No %1 model %2 — list_restore_models gives the ids").arg(task, id));
        }
        const QString jobId = restore->run(target, decompress, upscale);
        if (jobId.isEmpty())
            return failed(QStringLiteral("Could not start the restore"));
        QJsonObject out{{QStringLiteral("job_id"), jobId},
                        {QStringLiteral("target"), target},
                        {QStringLiteral("source"), QJsonObject::fromVariantMap(restore->targetInfo(target))}};
        const int wait = waitSeconds(args, 0);
        if (wait == 0)
            return ok(out);
        McpController *mcp = m_controller->mcp();
        const bool done = waitFor(wait * 1000, [&] {
            return !mcp->getJob(jobId).value(QStringLiteral("active")).toBool(true);
        });
        out.insert(QStringLiteral("done"), done);
        if (done) {
            waitFor(200, [] { return false; }); // the finished job adds its bin item on the next turn
            const QJsonObject job = mcp->getJob(jobId);
            out.insert(QStringLiteral("job"), job);
            const QString path = job.value(QStringLiteral("result")).toObject().value(QStringLiteral("path")).toString();
            for (const drift::MediaAsset &asset : m_controller->project()->assets()) {
                if (!path.isEmpty() && QDir::cleanPath(asset.path) == QDir::cleanPath(path))
                    out.insert(QStringLiteral("asset"), asset.id);
            }
        }
        return ok(out);
    }

    // ---- accent --------------------------------------------------------------------------------
    if (tool == QLatin1String("list_accents") || tool == QLatin1String("improve_accent")) {
        if (!accent)
            return err("unsupported", QStringLiteral("Improve accent is not available in this build"));
        if (tool == QLatin1String("list_accents")) {
            QJsonArray rows;
            for (const QVariant &v : accent->accents()) {
                QJsonObject row = QJsonObject::fromVariantMap(v.toMap());
                QJsonArray melodies;
                for (const QVariant &m : accent->intonations(row.value(QStringLiteral("id")).toString()))
                    melodies.append(m.toMap().value(QStringLiteral("id")).toString());
                row.insert(QStringLiteral("intonations"), melodies);
                if (!row.value(QStringLiteral("ready")).toBool())
                    row.insert(QStringLiteral("addons"),
                               QJsonArray::fromStringList(accent->installIds(row.value(QStringLiteral("id")).toString())));
                rows.append(row);
            }
            return ok({{QStringLiteral("accents"), rows}, {QStringLiteral("intonation"), accent->intonation()}});
        }
        if (accent->running())
            return err("busy", QStringLiteral("An accent is already being improved — ai_feature_status, or cancel_ai_feature({feature:\"accent\"})"));
        // {clip} (or {track, index}) is one clip; {track} alone is every clip with sound on it.
        QString target;
        if (args.contains(QStringLiteral("track")) && !args.contains(QStringLiteral("index"))
            && !args.contains(QStringLiteral("clip"))) {
            const int track = args.value(QStringLiteral("track")).toInt(-1);
            if (track < 0 || track >= m_controller->project()->tracks().size())
                return err("not_found", QStringLiteral("No track %1").arg(track));
            target = QStringLiteral("track:%1").arg(track);
        } else {
            const ClipRef ref = resolveClip(args);
            if (!ref.valid())
                return clipRefError(args);
            if (!accent->canImprove(ref.track, ref.clip))
                return err("type_mismatch", QStringLiteral("This clip has no recording to change (no sound, or its track is locked)"));
            target = accent->targetForClip(ref.track, ref.clip);
        }
        if (args.value(QStringLiteral("restore")).toBool()) {
            return accent->restore(target) ? ok({{QStringLiteral("restored"), true}})
                                           : failed(QStringLiteral("Nothing to restore"));
        }
        const QString id = args.value(QStringLiteral("accent")).toString(accent->lastAccent());
        if (const QString melody = args.value(QStringLiteral("intonation")).toString(); !melody.isEmpty()) {
            const QVariantList offered = accent->intonations(id);
            if (std::none_of(offered.begin(), offered.end(), [&melody](const QVariant &m) {
                    return m.toMap().value(QStringLiteral("id")).toString() == melody;
                }))
                return err("bad_args", QStringLiteral("The accent %1 has no intonation %2 — list_accents gives them").arg(id, melody));
            accent->setIntonation(melody);
        }
        const QStringList missing = accent->installIds(id);
        bool known = false;
        for (const QVariant &v : accent->accents())
            known = known || v.toMap().value(QStringLiteral("id")).toString() == id;
        if (!known)
            return err("bad_args", QStringLiteral("No accent %1 — list_accents gives the ids").arg(id));
        if (!accent->isReady(id) && !missing.isEmpty()) {
            QJsonObject out = err("model_missing", QStringLiteral("The %1 accent needs add-ons: install_addons({ids}), then try again").arg(id));
            out.insert(QStringLiteral("addons"), QJsonArray::fromStringList(missing));
            return out;
        }
        const auto wordList = [accent] {
            QJsonArray out;
            for (const QVariant &v : accent->words())
                out.append(QJsonObject::fromVariantMap(v.toMap()));
            return out;
        };
        const QJsonArray words = args.value(QStringLiteral("words")).toArray();
        if (!words.isEmpty()) {
            if (accent->wordsTarget() != target || accent->words().size() != words.size())
                return err("bad_args", QStringLiteral("words replaces the lines of the last only_words run on this clip or track, one string per line (%1 now)")
                                           .arg(accent->wordsTarget() == target ? accent->words().size() : 0));
            for (int i = 0; i < words.size(); ++i)
                accent->setWord(i, words.at(i).toString());
        }
        const bool onlyWords = args.value(QStringLiteral("only_words")).toBool();
        const bool anyLanguage = args.value(QStringLiteral("any_language")).toBool();
        bool finished = false;
        bool success = false;
        QString finishMessage;
        const QMetaObject::Connection connection =
            QObject::connect(accent, &AccentController::finished, [&](bool okay, const QString &text) {
                finished = true;
                success = okay;
                finishMessage = text;
            });
        if (!(onlyWords ? accent->readWords(target, id, anyLanguage) : accent->improve(target, id, anyLanguage))) {
            QObject::disconnect(connection);
            return failed(QStringLiteral("Could not start"));
        }
        const int wait = waitSeconds(args, 900);
        const bool done = wait > 0 && waitFor(wait * 1000, [&] { return finished; });
        QObject::disconnect(connection);
        if (!done)
            return ok({{QStringLiteral("started"), true}, {QStringLiteral("progress"), accent->progress()},
                       {QStringLiteral("status"), accent->status()}});
        if (!success) {
            QJsonObject out = err("failed", finishMessage);
            if (accent->otherLanguage())
                out.insert(QStringLiteral("hint"), QStringLiteral("If the recording is in the accent's language after all, pass any_language:true"));
            return out;
        }
        QJsonObject out{{QStringLiteral("done"), true}, {QStringLiteral("message"), finishMessage}};
        if (!accent->words().isEmpty())
            out.insert(QStringLiteral("words"), wordList());
        return ok(out);
    }

    // ---- vocal / music separation --------------------------------------------------------------
    if (tool == QLatin1String("separate_stems")) {
        if (!vocals)
            return err("unsupported", QStringLiteral("The vocal remover is not available in this build"));
        if (!vocals->modelReady())
            return modelMissing(QStringLiteral("Separating voice and music"), {QStringLiteral("htdemucs.v4")});
        if (vocals->running())
            return err("busy", QStringLiteral("A separation is already running — ai_feature_status, or cancel_ai_feature({feature:\"stems\"})"));
        const ClipRef ref = resolveClip(args);
        if (!ref.valid())
            return clipRefError(args);
        const QString outputName = args.value(QStringLiteral("output")).toString(QStringLiteral("both"));
        int output = VocalRemoverController::Both;
        if (outputName == QLatin1String("vocals"))
            output = VocalRemoverController::VocalsOnly;
        else if (outputName == QLatin1String("music"))
            output = VocalRemoverController::MusicOnly;
        else if (outputName != QLatin1String("both"))
            return err("bad_args", QStringLiteral("output is vocals, music or both"));
        if (!vocals->canProcess(ref.track, ref.clip))
            return err("type_mismatch", QStringLiteral("This clip has no sound to separate"));

        const QSet<QString> before = clipIds(*m_controller->project());
        bool finished = false;
        bool success = false;
        QString finishMessage;
        const QMetaObject::Connection connection =
            QObject::connect(vocals, &VocalRemoverController::finished, [&](bool okay, const QString &text) {
                finished = true;
                success = okay;
                finishMessage = text;
            });
        vocals->separateClip(ref.track, ref.clip, output);
        if (!vocals->running() && !finished) {
            QObject::disconnect(connection);
            return failed(QStringLiteral("Could not start the separation"));
        }
        const int wait = waitSeconds(args, 600);
        const bool done = wait > 0 && waitFor(wait * 1000, [&] { return finished || !vocals->running(); });
        QObject::disconnect(connection);
        if (!done)
            return ok({{QStringLiteral("started"), true}, {QStringLiteral("progress"), vocals->progress()},
                       {QStringLiteral("status"), vocals->status()}});
        if (finished && !success)
            return err("failed", finishMessage);
        QSet<QString> after = clipIds(*m_controller->project());
        after.subtract(before);
        QJsonArray added;
        for (const QString &id : std::as_const(after))
            added.append(id);
        return ok({{QStringLiteral("done"), true}, {QStringLiteral("message"), finishMessage},
                   {QStringLiteral("output"), outputName}, {QStringLiteral("clip"), ref.id},
                   {QStringLiteral("newClips"), added}});
    }

    // ---- smart short clips ----------------------------------------------------------------------
    if (tool == QLatin1String("find_highlights") || tool == QLatin1String("make_short_clips")) {
        if (!shorts)
            return err("unsupported", QStringLiteral("Short clips are not available in this build"));
        if (shorts->busy())
            return err("busy", QStringLiteral("Short clips are already working — ai_feature_status, or cancel_ai_feature({feature:\"highlights\"})"));
        bool finished = false;
        bool success = false;
        QString finishMessage;
        const QMetaObject::Connection connection =
            QObject::connect(shorts, &ShortClipsController::finished, [&](bool okay, const QString &text) {
                finished = true;
                success = okay;
                finishMessage = text;
            });
        const auto finish = [&](int wait) -> QJsonObject {
            const bool done = wait > 0 && waitFor(wait * 1000, [&] { return finished || !shorts->busy(); });
            QObject::disconnect(connection);
            if (!done)
                return ok({{QStringLiteral("started"), true}, {QStringLiteral("progress"), shorts->progress()},
                           {QStringLiteral("status"), shorts->status()}});
            if (finished && !success)
                return err("failed", finishMessage);
            QJsonObject out = shortsState();
            out.insert(QStringLiteral("done"), true);
            out.insert(QStringLiteral("message"), finishMessage);
            return ok(out);
        };

        if (tool == QLatin1String("find_highlights")) {
            const ClipRef ref = resolveClip(args);
            if (!ref.valid()) {
                QObject::disconnect(connection);
                return clipRefError(args);
            }
            m_controller->selectClip(ref.track, ref.clip);
            if (!shorts->canAnalyze()) {
                QObject::disconnect(connection);
                return err("type_mismatch", shorts->sourceHint());
            }
            if (args.value(QStringLiteral("length")).isDouble())
                shorts->setTargetSeconds(qBound(15, int(args.value(QStringLiteral("length")).toDouble()), 60));
            if (args.contains(QStringLiteral("keywords")))
                shorts->setKeywords(args.value(QStringLiteral("keywords")).toString());
            if (!shorts->analyze(args.value(QStringLiteral("language")).toString().trimmed())) {
                QObject::disconnect(connection);
                return failed(QStringLiteral("Could not look for highlights"));
            }
            return finish(waitSeconds(args, 900));
        }

        const int count = int(shorts->segments().size());
        if (count == 0) {
            QObject::disconnect(connection);
            return err("bad_state", QStringLiteral("No highlights yet: run find_highlights first"));
        }
        if (args.contains(QStringLiteral("picks"))) {
            const QJsonArray picks = args.value(QStringLiteral("picks")).toArray();
            for (const QJsonValue &p : picks) {
                const int i = p.toInt(-1);
                if (i < 0 || i >= count) {
                    QObject::disconnect(connection);
                    return err("bad_args", QStringLiteral("picks are highlight indexes, 0..%1").arg(count - 1));
                }
            }
            shorts->setAllChecked(false);
            for (const QJsonValue &p : picks)
                shorts->setChecked(p.toInt(), true);
        }
        if (args.contains(QStringLiteral("captions")))
            shorts->setCaptions(args.value(QStringLiteral("captions")).toBool());
        if (!shorts->create()) {
            QObject::disconnect(connection);
            return failed(QStringLiteral("Could not make the shorts"));
        }
        return finish(waitSeconds(args, 900));
    }

    // ---- media auto-tagging ---------------------------------------------------------------------
    if (tool == QLatin1String("tag_media") || tool == QLatin1String("list_media_tags")
        || tool == QLatin1String("remove_media_tags")) {
        if (!tagging)
            return err("unsupported", QStringLiteral("Media tagging is not available in this build"));
        const auto mediaRows = [&](const QStringList &only, const QString &tag) {
            QJsonArray rows;
            for (const QVariant &v : tagging->taggedMedia()) {
                const QVariantMap row = v.toMap();
                if (!only.isEmpty() && !only.contains(row.value(QStringLiteral("assetId")).toString()))
                    continue;
                if (!tag.isEmpty()) {
                    bool match = false;
                    for (const QString &t : row.value(QStringLiteral("tags")).toStringList())
                        match = match || t.contains(tag, Qt::CaseInsensitive);
                    if (!match)
                        continue;
                }
                rows.append(QJsonObject::fromVariantMap(row));
            }
            return rows;
        };

        if (tool == QLatin1String("list_media_tags")) {
            tagging->refreshModels();
            return ok({{QStringLiteral("media"), mediaRows({}, args.value(QStringLiteral("tag")).toString().trimmed())},
                       {QStringLiteral("untagged"), tagging->untaggedCount()},
                       {QStringLiteral("canSee"), tagging->canSee()},
                       {QStringLiteral("canHear"), tagging->canHear()},
                       {QStringLiteral("running"), tagging->running()}});
        }
        if (tool == QLatin1String("remove_media_tags")) {
            const QString id = assetId(args.value(QStringLiteral("asset")));
            if (id.isEmpty())
                return err("not_found", QStringLiteral("Unknown asset"));
            const QString tag = args.value(QStringLiteral("tag")).toString().trimmed();
            const bool changed = tag.isEmpty() ? tagging->clearTags({id}) : tagging->removeTag(id, tag);
            return ok({{QStringLiteral("changed"), changed}, {QStringLiteral("media"), mediaRows({id}, {})}});
        }

        tagging->refreshModels();
        if (!tagging->canSee() && !tagging->canHear())
            return modelMissing(QStringLiteral("Media tagging"), {QStringLiteral("object.yolox-tiny"), QStringLiteral("audio.clap")});
        if (tagging->running())
            return err("busy", QStringLiteral("Tagging is already running — ai_feature_status, or cancel_ai_feature({feature:\"tagging\"})"));
        QStringList ids;
        for (const QJsonValue &ref : args.value(QStringLiteral("assets")).toArray()) {
            const QString id = assetId(ref);
            if (id.isEmpty())
                return err("not_found", QStringLiteral("Unknown asset %1").arg(ref.toVariant().toString()));
            ids.append(id);
        }
        const bool again = args.value(QStringLiteral("again")).toBool();
        if (ids.isEmpty() && !again && tagging->untaggedCount() == 0)
            return ok({{QStringLiteral("done"), true}, {QStringLiteral("nothing"), true}, {QStringLiteral("media"), mediaRows({}, {})}});
        bool finished = false;
        QString finishMessage;
        bool success = false;
        const QMetaObject::Connection connection =
            QObject::connect(tagging, &MediaTaggingController::finished, [&](bool okay, const QString &text) {
                finished = true;
                success = okay;
                finishMessage = text;
            });
        const bool started = !ids.isEmpty() ? tagging->tagAssets(ids, again) : again ? tagging->tagAll() : tagging->tagUntagged();
        if (!started) {
            QObject::disconnect(connection);
            return failed(QStringLiteral("Nothing to tag: video, image and audio items only"));
        }
        const int wait = waitSeconds(args, 300);
        const bool done = wait > 0 && waitFor(wait * 1000, [&] { return finished || !tagging->running(); });
        QObject::disconnect(connection);
        if (!done)
            return ok({{QStringLiteral("started"), true}, {QStringLiteral("progress"), tagging->progress()},
                       {QStringLiteral("status"), tagging->status()}});
        if (finished && !success)
            return err("failed", finishMessage);
        return ok({{QStringLiteral("done"), true}, {QStringLiteral("message"), finishMessage},
                   {QStringLiteral("media"), mediaRows(ids, {})}});
    }

    // ---- AI Fill --------------------------------------------------------------------------------
    if (tool == QLatin1String("ai_fill")) {
        QString source;
        QString kind;
        const QJsonValue lottie = args.value(QStringLiteral("lottie"));
        const QString svg = args.value(QStringLiteral("svg")).toString().trimmed();
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        const int given = int(!lottie.isUndefined() && !lottie.isNull()) + int(!svg.isEmpty()) + int(!path.isEmpty());
        if (given != 1)
            return err("bad_args", QStringLiteral("Pass exactly one of svg (SVG text), lottie (Lottie JSON) or path (a .svg / .json file)"));
        if (!svg.isEmpty()) {
            source = svg;
            kind = QStringLiteral("svg");
        } else if (!path.isEmpty()) {
            const QFileInfo info(path);
            if (!info.isAbsolute() || !info.isFile())
                return err("not_found", QStringLiteral("No file at %1 (an absolute path)").arg(QDir::toNativeSeparators(path)));
            const QString suffix = info.suffix().toLower();
            if (suffix != QLatin1String("svg") && suffix != QLatin1String("json"))
                return err("bad_args", QStringLiteral("path must be a .svg or Lottie .json file"));
            source = info.absoluteFilePath();
            kind = suffix == QLatin1String("svg") ? QStringLiteral("svg") : QStringLiteral("lottie");
        } else {
            source = lottie.isObject() ? QString::fromUtf8(QJsonDocument(lottie.toObject()).toJson(QJsonDocument::Compact))
                                       : lottie.toString().trimmed();
            kind = QStringLiteral("lottie");
        }

        QVariantMap region{{QStringLiteral("start"), args.value(QStringLiteral("start")).toDouble(-1)},
                           {QStringLiteral("end"), args.value(QStringLiteral("end")).toDouble(-1)},
                           {QStringLiteral("track"), args.value(QStringLiteral("track")).toInt(-1)},
                           {QStringLiteral("prompt"), args.value(QStringLiteral("prompt")).toString()},
                           {QStringLiteral("title"), args.value(QStringLiteral("title")).toString()}};
        if (args.contains(QStringLiteral("clip"))) {
            const QString id = args.value(QStringLiteral("clip")).toString().trimmed();
            if (!m_controller->aiFillVersions(id).value(QStringLiteral("ok")).toBool())
                return err("not_found", QStringLiteral("%1 is not an AI Fill clip — omit clip to add a new one").arg(id));
            region.insert(QStringLiteral("clipId"), id);
        }
        for (const char *key : {"area", "point"}) {
            if (args.value(QLatin1String(key)).isObject())
                region.insert(QLatin1String(key), args.value(QLatin1String(key)).toObject().toVariantMap());
        }
        const QVariantMap reply = m_controller->commitAiFill(region, source, kind);
        if (!reply.value(QStringLiteral("ok")).toBool())
            return err("bad_args", reply.value(QStringLiteral("error")).toString());
        QJsonObject out = QJsonObject::fromVariantMap(reply);
        out.remove(QStringLiteral("ok"));
        return ok(out);
    }
    if (tool == QLatin1String("ai_fill_versions") || tool == QLatin1String("switch_ai_fill_version")) {
        const QString id = args.value(QStringLiteral("clip")).toString().trimmed();
        const QVariantMap versions = m_controller->aiFillVersions(id);
        if (!versions.value(QStringLiteral("ok")).toBool())
            return err("not_found", QStringLiteral("%1 is not an AI Fill clip").arg(id));
        if (tool == QLatin1String("switch_ai_fill_version")) {
            const int count = int(versions.value(QStringLiteral("versions")).toList().size());
            const int index = args.value(QStringLiteral("index")).toInt(-1);
            if (index < 0 || index >= count)
                return err("bad_args", QStringLiteral("index is 0..%1").arg(count - 1));
            const QString error = m_controller->switchAiFillVersion(id, index);
            if (!error.isEmpty())
                return err("failed", error);
        }
        QJsonObject out = QJsonObject::fromVariantMap(m_controller->aiFillVersions(id));
        out.remove(QStringLiteral("ok"));
        return ok(out);
    }

    return err("unknown_op", tool);
}

} // namespace drift::mcp
