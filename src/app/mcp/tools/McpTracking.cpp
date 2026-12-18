// Dafin: the tracking toolbox — point and planar motion tracking for agents, on top of
// TrackingController (the Tracking panel and the timeline toolbar's Motion tracking button).
//
// Every op addresses the tracked VIDEO clip with the usual clip reference and a tracker by id,
// except follow_object / stop_follow, whose clip is the element that follows (title, sticker,
// picture-in-picture) and whose optional host is the video under it. Positions are normalized to
// the video's frame (0..1, top-left origin). The controller reports refusals through the status
// line, so each op listens to AppController::lastMessageChanged while it runs and returns a
// warning it saw as the error detail.

#include "app/mcp/tools/McpDispatcher.h"

#include "app/editor/AppController.h"
#include "app/jobs/vision/TrackingController.h"
#include "app/mcp/protocol/McpJson.h"
#include "core/base/Time.h"
#include "core/project/Project.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <cmath>
#include <utility>

namespace drift::mcp {

namespace {

const QSet<QString> &trackingOps()
{
    static const QSet<QString> k = {
        QStringLiteral("list_trackers"),     QStringLiteral("add_tracker"),        QStringLiteral("set_tracker"),
        QStringLiteral("track_motion"),      QStringLiteral("tracking_status"),    QStringLiteral("cancel_tracking"),
        QStringLiteral("attach_to_tracker"), QStringLiteral("detach_from_tracker"), QStringLiteral("add_tracker_mask"),
        QStringLiteral("remove_tracker"),    QStringLiteral("tracker_frame"),      QStringLiteral("follow_object"),
        QStringLiteral("stop_follow"),
    };
    return k;
}

double number(const QJsonObject &args, const char *key, double fallback)
{
    const QJsonValue v = args.value(QLatin1String(key));
    return v.isDouble() ? v.toDouble() : fallback;
}

bool unitRange(double v)
{
    return std::isfinite(v) && v >= 0.0 && v <= 1.0;
}

// The last warning or error the editor put on its status line while this object lived.
class MessageCapture
{
public:
    explicit MessageCapture(AppController *app)
        : m_app(app)
    {
        m_connection = QObject::connect(app, &AppController::lastMessageChanged, [this] {
            const QString severity = m_app->lastMessageSeverity();
            if (severity == QLatin1String("warning") || severity == QLatin1String("error"))
                m_text = m_app->lastMessage();
        });
    }
    ~MessageCapture() { QObject::disconnect(m_connection); }
    QString text() const { return m_text; }

private:
    AppController *m_app = nullptr;
    QMetaObject::Connection m_connection;
    QString m_text;
};

// Runs the event loop until `done` or `ms` elapse, checking every 50 ms. True when `done`.
template<typename Done>
bool waitFor(int ms, Done done)
{
    QElapsedTimer clock;
    clock.start();
    while (!done()) {
        if (clock.elapsed() >= ms)
            return false;
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return true;
}

QJsonObject findTracker(TrackingController *tracking, const QString &clipId, const QString &trackerId)
{
    for (const QVariant &v : tracking->trackers(clipId)) {
        const QVariantMap row = v.toMap();
        if (row.value(QStringLiteral("id")).toString() == trackerId)
            return QJsonObject::fromVariantMap(row);
    }
    return {};
}

QJsonObject noTracker(const QString &trackerId)
{
    return err("not_found", QStringLiteral("No tracker %1 on that clip — see list_trackers").arg(trackerId));
}

} // namespace

QJsonObject McpDispatcher::opTracking(const QString &tool, const QJsonObject &args)
{
    if (!trackingOps().contains(tool))
        return err("unknown_op", tool);
    TrackingController *tracking = m_controller->tracking();
    if (!tracking)
        return err("unsupported", QStringLiteral("Tracking is not available in this build"));

    if (tool == QLatin1String("tracking_status")) {
        return ok({{QStringLiteral("busy"), tracking->busy()},
                   {QStringLiteral("progress"), tracking->progress()},
                   {QStringLiteral("tracker"), tracking->busyTrackerId()},
                   {QStringLiteral("auto"), tracking->busyAuto()},
                   {QStringLiteral("follower"), tracking->busyFollowerId()}});
    }
    if (tool == QLatin1String("cancel_tracking")) {
        const bool wasBusy = tracking->busy();
        tracking->cancel();
        return ok({{QStringLiteral("cancelled"), wasBusy}});
    }

    const ClipRef ref = resolveClip(args);
    if (!ref.valid())
        return clipRefError(args);
    const drift::Clip &clip = m_controller->project()->tracks().at(ref.track).clips.at(ref.clip);
    const double clipStart = drift::usToSeconds(clip.timelineStart);
    const double clipEnd = drift::usToSeconds(clip.timelineEnd());
    const QString trackerId = args.value(QStringLiteral("tracker")).toString().trimmed();
    MessageCapture message(m_controller);

    // Seconds on the timeline inside the clip: `key` if given, else the playhead clamped into it.
    const auto timeIn = [&](const char *key, double fallback, double *out) -> QJsonObject {
        const double at = number(args, key, fallback);
        if (!std::isfinite(at) || at < clipStart || at > clipEnd)
            return err("bad_args", QStringLiteral("%1 must be inside the clip, %2..%3 s")
                                       .arg(QLatin1String(key))
                                       .arg(clipStart, 0, 'f', 3)
                                       .arg(clipEnd, 0, 'f', 3));
        *out = at;
        return {};
    };
    const double playheadInClip = qBound(clipStart, m_controller->playheadSeconds(), clipEnd);

    // ---- follow_object / stop_follow: `clip` is the element that follows -------------------
    if (tool == QLatin1String("follow_object")) {
        const double x = number(args, "x", -1.0);
        const double y = number(args, "y", -1.0);
        if (!unitRange(x) || !unitRange(y))
            return err("bad_args", QStringLiteral("x and y are the point's place in the video frame, 0..1"));
        double at = 0.0;
        if (const QJsonObject bad = timeIn("at", playheadInClip, &at); !bad.isEmpty())
            return bad;
        m_controller->setPlayheadSeconds(at);
        QString host = args.value(QStringLiteral("host")).toString().trimmed();
        if (host.isEmpty())
            host = tracking->videoUnder(ref.id).value(QStringLiteral("clipId")).toString();
        if (host.isEmpty())
            return err("not_found", QStringLiteral("No video under this clip at %1 s — pass host (the video clip's id)")
                                        .arg(at, 0, 'f', 3));
        const QStringList ids = tracking->startMotionFollow(host, {ref.id}, x, y, number(args, "box", -1.0));
        if (ids.isEmpty())
            return err("bad_args", message.text().isEmpty()
                                       ? QStringLiteral("This clip cannot follow that video (the host must be a video "
                                                        "clip; the follower a title, sticker, image or other picture)")
                                       : message.text());
        if (args.contains(QStringLiteral("center")))
            tracking->setMotionCenter(ref.id, args.value(QStringLiteral("center")).toBool());
        const int wait = qBound(0, int(number(args, "wait", 60.0)), 600);
        bool complete = false;
        if (wait > 0) {
            QElapsedTimer idle;
            idle.start();
            complete = waitFor(wait * 1000, [&] {
                const QVariantMap info = tracking->motionInfo(ref.id);
                if (!info.value(QStringLiteral("following")).toBool() || info.value(QStringLiteral("lost")).toBool())
                    return true;
                const double lo = info.value(QStringLiteral("startSeconds")).toDouble();
                const double hi = info.value(QStringLiteral("endSeconds")).toDouble();
                const double frame = 1.0 / double(qMax(1, m_controller->project()->fps()));
                if (lo >= 0.0 && lo <= clipStart + 2 * frame && hi >= clipEnd - 2 * frame)
                    return true;
                if (tracking->busy())
                    idle.restart();
                return idle.elapsed() > 1500; // nothing more is being tracked
            });
        }
        QJsonObject out = QJsonObject::fromVariantMap(tracking->motionInfo(ref.id));
        out.insert(QStringLiteral("tracker"), ids.first());
        out.insert(QStringLiteral("complete"), complete);
        if (!message.text().isEmpty())
            out.insert(QStringLiteral("message"), message.text());
        return ok(out);
    }
    if (tool == QLatin1String("stop_follow")) {
        if (!tracking->motionInfo(ref.id).value(QStringLiteral("following")).toBool())
            return err("not_found", QStringLiteral("This clip follows nothing — see list_trackers on it"));
        tracking->stopMotionFollow(ref.id);
        return ok({{QStringLiteral("clip"), ref.id}, {QStringLiteral("following"), false}});
    }

    // ---- reads ---------------------------------------------------------------------------
    if (tool == QLatin1String("list_trackers")) {
        return ok({{QStringLiteral("clip"), ref.id},
                   {QStringLiteral("trackers"), QJsonArray::fromVariantList(tracking->trackers(ref.id))},
                   {QStringLiteral("candidates"), QJsonArray::fromVariantList(tracking->targetCandidates(ref.track, ref.clip))},
                   {QStringLiteral("driven_by"), QJsonArray::fromVariantList(tracking->trackersDriving(ref.id))},
                   {QStringLiteral("follow"), QJsonObject::fromVariantMap(tracking->motionInfo(ref.id))},
                   {QStringLiteral("busy"), tracking->busy()}});
    }
    if (tool == QLatin1String("tracker_frame")) {
        if (findTracker(tracking, ref.id, trackerId).isEmpty())
            return noTracker(trackerId);
        double at = 0.0;
        if (const QJsonObject bad = timeIn("at", playheadInClip, &at); !bad.isEmpty())
            return bad;
        QJsonObject out = QJsonObject::fromVariantMap(tracking->trackerFrame(ref.track, ref.clip, trackerId, at));
        out.remove(QStringLiteral("trail"));
        QJsonArray strip;
        for (const QVariant &v : tracking->confidenceStrip(ref.track, ref.clip, trackerId, 20))
            strip.append(v.toDouble());
        out.insert(QStringLiteral("at"), at);
        out.insert(QStringLiteral("confidence"), strip);
        return ok(out);
    }

    // ---- trackers ------------------------------------------------------------------------
    if (tool == QLatin1String("add_tracker")) {
        double at = 0.0;
        if (const QJsonObject bad = timeIn("at", playheadInClip, &at); !bad.isEmpty())
            return bad;
        m_controller->setPlayheadSeconds(at);
        QString id;
        if (args.contains(QStringLiteral("region"))) {
            QVariantList region;
            for (const QJsonValue &v : args.value(QStringLiteral("region")).toArray()) {
                const QJsonObject p = v.toObject();
                const double px = p.value(QStringLiteral("x")).toDouble(-1.0);
                const double py = p.value(QStringLiteral("y")).toDouble(-1.0);
                if (!unitRange(px) || !unitRange(py))
                    return err("bad_args", QStringLiteral("region points are {x, y} in 0..1"));
                region.append(QVariantMap{{QStringLiteral("x"), px}, {QStringLiteral("y"), py}});
            }
            if (region.size() < 4)
                return err("bad_args", QStringLiteral("A planar tracker's region needs at least 4 corners"));
            id = tracking->addPlanarTracker(ref.id, region);
        } else {
            const double x = number(args, "x", -1.0);
            const double y = number(args, "y", -1.0);
            if (!unitRange(x) || !unitRange(y))
                return err("bad_args", QStringLiteral("Pass x and y (0..1) for a point tracker, or region for a planar one"));
            id = tracking->addPointTracker(ref.id, x, y);
            for (const QJsonValue &v : args.value(QStringLiteral("points")).toArray()) {
                const QJsonObject p = v.toObject();
                const double px = p.value(QStringLiteral("x")).toDouble(-1.0);
                const double py = p.value(QStringLiteral("y")).toDouble(-1.0);
                if (!id.isEmpty() && unitRange(px) && unitRange(py))
                    tracking->addTrackerPoint(ref.id, id, px, py);
            }
        }
        if (id.isEmpty()) {
            if (tracking->busy())
                return err("busy", QStringLiteral("Tracking is running — wait, or cancel_tracking"));
            return err("type_mismatch", QStringLiteral("Only a video clip with a file can be tracked"));
        }
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (!name.isEmpty())
            tracking->setTrackerProperty(ref.id, id, QStringLiteral("name"), name);
        QJsonObject out = findTracker(tracking, ref.id, id);
        out.insert(QStringLiteral("tracker"), id);
        out.insert(QStringLiteral("clip"), ref.id);
        return ok(out);
    }

    if (findTracker(tracking, ref.id, trackerId).isEmpty())
        return noTracker(trackerId);

    if (tool == QLatin1String("set_tracker")) {
        if (tracking->busy() && !tracking->busyAuto())
            return err("busy", QStringLiteral("Tracking is running — wait, or cancel_tracking"));
        static const std::pair<const char *, const char *> kProps[] = {
            {"name", "name"}, {"solve", "solve"}, {"min_confidence", "minConfidence"},
            {"pattern_size", "patternSize"}, {"search_size", "searchSize"}};
        for (const auto &[arg, key] : kProps) {
            if (args.contains(QLatin1String(arg)))
                tracking->setTrackerProperty(ref.id, trackerId, QLatin1String(key),
                                             args.value(QLatin1String(arg)).toVariant());
        }
        if (args.contains(QStringLiteral("point")) || args.contains(QStringLiteral("region"))) {
            double at = 0.0;
            if (const QJsonObject bad = timeIn("at", playheadInClip, &at); !bad.isEmpty())
                return bad;
            m_controller->setPlayheadSeconds(at);
            if (args.contains(QStringLiteral("point"))) {
                const QJsonObject p = args.value(QStringLiteral("point")).toObject();
                const double px = p.value(QStringLiteral("x")).toDouble(-1.0);
                const double py = p.value(QStringLiteral("y")).toDouble(-1.0);
                if (!unitRange(px) || !unitRange(py))
                    return err("bad_args", QStringLiteral("point is {index, x, y} with x, y in 0..1"));
                tracking->setTrackerPoint(ref.track, ref.clip, trackerId, p.value(QStringLiteral("index")).toInt(0), px, py);
            } else {
                QVariantList region;
                for (const QJsonValue &v : args.value(QStringLiteral("region")).toArray())
                    region.append(v.toObject().toVariantMap());
                tracking->correctPlanarCorners(ref.track, ref.clip, trackerId, region);
            }
        }
        QJsonObject out = findTracker(tracking, ref.id, trackerId);
        if (!message.text().isEmpty())
            out.insert(QStringLiteral("message"), message.text());
        return ok(out);
    }

    if (tool == QLatin1String("track_motion")) {
        const QString direction = args.value(QStringLiteral("direction")).toString(QStringLiteral("both"));
        if (direction != QLatin1String("forward") && direction != QLatin1String("backward")
            && direction != QLatin1String("both"))
            return err("bad_args", QStringLiteral("direction is forward, backward or both"));
        const int wait = qBound(0, int(number(args, "wait", 120.0)), 600);
        if (direction == QLatin1String("both") && wait == 0)
            return err("bad_args", QStringLiteral("direction both runs two passes and needs wait > 0"));
        if (tracking->busy() && !tracking->busyAuto())
            return err("busy", QStringLiteral("Tracking is already running — wait, or cancel_tracking"));
        const double reference = findTracker(tracking, ref.id, trackerId).value(QStringLiteral("referenceSeconds")).toDouble(playheadInClip);
        double from = 0.0;
        if (const QJsonObject bad = timeIn("from", qBound(clipStart, reference, clipEnd), &from); !bad.isEmpty())
            return bad;

        QJsonArray passes;
        bool finished = true;
        const QStringList dirs = direction == QLatin1String("both")
                                     ? QStringList{QStringLiteral("forward"), QStringLiteral("backward")}
                                     : QStringList{direction};
        for (const QString &dir : dirs) {
            m_controller->setPlayheadSeconds(from);
            tracking->track(ref.id, trackerId, dir == QLatin1String("forward"), false);
            if (!tracking->busy()) {
                // Refused at once (nothing left that way, a planar outline missing at this frame…).
                passes.append(QJsonObject{{QStringLiteral("direction"), dir},
                                          {QStringLiteral("ran"), false},
                                          {QStringLiteral("message"), message.text()}});
                continue;
            }
            if (wait == 0)
                return ok({{QStringLiteral("started"), true},
                           {QStringLiteral("direction"), dir},
                           {QStringLiteral("hint"), QStringLiteral("tracking_status shows progress; list_trackers the result")}});
            const bool done = waitFor(wait * 1000, [&] { return !tracking->busy(); });
            passes.append(QJsonObject{{QStringLiteral("direction"), dir},
                                      {QStringLiteral("ran"), true},
                                      {QStringLiteral("done"), done},
                                      {QStringLiteral("message"), message.text()}});
            if (!done) {
                finished = false;
                break; // still tracking: the caller can wait with tracking_status
            }
        }
        QJsonObject out = findTracker(tracking, ref.id, trackerId);
        out.insert(QStringLiteral("passes"), passes);
        out.insert(QStringLiteral("finished"), finished);
        out.insert(QStringLiteral("clipRange"), QJsonArray{clipStart, clipEnd});
        return ok(out);
    }

    if (tool == QLatin1String("attach_to_tracker")) {
        const QString mode = args.value(QStringLiteral("mode")).toString(QStringLiteral("follow"));
        QString target = args.value(QStringLiteral("target")).toString().trimmed();
        if (mode == QLatin1String("stabilize")) {
            const QString via = args.value(QStringLiteral("via")).toString(QStringLiteral("clip"));
            if (via != QLatin1String("clip") && via != QLatin1String("camera"))
                return err("bad_args", QStringLiteral("via is clip or camera"));
            tracking->setStabilize(ref.id, trackerId, via);
            target = ref.id;
            const QJsonValue zoom = args.value(QStringLiteral("zoom"));
            if (zoom.isString() && zoom.toString() == QLatin1String("fill"))
                tracking->autoZoom(ref.id, trackerId);
            else if (zoom.isDouble())
                tracking->setTargetZoom(ref.id, trackerId, ref.id, qBound(1.0, zoom.toDouble(), 4.0));
        } else if (mode == QLatin1String("follow") || mode == QLatin1String("mask")) {
            if (target.isEmpty())
                return err("bad_args", QStringLiteral("target (a clip id from list_trackers candidates) is required"));
            if (target == ref.id)
                return err("bad_args", QStringLiteral("A clip cannot follow its own tracker; use mode stabilize"));
            tracking->setTarget(ref.id, trackerId, target,
                                mode == QLatin1String("follow") ? QStringLiteral("followClip") : QStringLiteral("mask"));
            if (args.contains(QStringLiteral("center")))
                tracking->setTargetCenter(ref.id, trackerId, target, args.value(QStringLiteral("center")).toBool());
        } else {
            return err("bad_args", QStringLiteral("mode is follow, mask or stabilize"));
        }
        const QJsonObject row = findTracker(tracking, ref.id, trackerId);
        bool attached = false;
        for (const QJsonValue &v : row.value(QStringLiteral("targets")).toArray())
            attached = attached || v.toObject().value(QStringLiteral("clipId")).toString() == target;
        if (!attached)
            return err("bad_args", message.text().isEmpty() ? QStringLiteral("That clip cannot take this tracker") : message.text());
        QJsonObject out = row;
        if (!message.text().isEmpty())
            out.insert(QStringLiteral("message"), message.text());
        if (mode == QLatin1String("stabilize"))
            out.insert(QStringLiteral("fillZoom"), tracking->fillZoom(ref.id, trackerId));
        return ok(out);
    }

    if (tool == QLatin1String("detach_from_tracker")) {
        const QString target = args.value(QStringLiteral("target")).toString().trimmed();
        tracking->removeTarget(ref.id, trackerId, target.isEmpty() ? ref.id : target);
        return ok(findTracker(tracking, ref.id, trackerId));
    }

    if (tool == QLatin1String("add_tracker_mask")) {
        const QString mask = tracking->addMaskForTracker(ref.id, trackerId);
        if (mask.isEmpty())
            return err("bad_args", tracking->busy() ? QStringLiteral("Tracking is running — wait, or cancel_tracking")
                                                    : QStringLiteral("No mask could be drawn from this tracker"));
        return ok({{QStringLiteral("mask"), mask}, {QStringLiteral("tracker"), findTracker(tracking, ref.id, trackerId)}});
    }

    if (tool == QLatin1String("remove_tracker")) {
        tracking->removeTracker(ref.id, trackerId, !args.value(QStringLiteral("keep_keys")).toBool());
        if (!findTracker(tracking, ref.id, trackerId).isEmpty())
            return err("busy", QStringLiteral("The tracker could not be removed while tracking runs"));
        return ok({{QStringLiteral("removed"), trackerId}});
    }

    return err("unknown_op", tool);
}

} // namespace drift::mcp
