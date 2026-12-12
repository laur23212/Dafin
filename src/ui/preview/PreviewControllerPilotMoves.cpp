// Dafin: the Pilot's camera moves (docs/pilot-keyframe-camera.md, "Camera moves"). The shots are
// planned by the Qt-free engine/render3d/scene/CameraMoves.* (tests/tst_cameramoves.cpp); this file
// picks what they are about, shows and previews them in the Pilot, and writes them as camera keys.
#include "ui/preview/PreviewController.h"

#include "app/editor/AppController.h"
#include "app/editor/AppControllerDetail.h"
#include "core/edit/TimelineOps.h"
#include "engine/render3d/scene/CameraMoves.h"
#include "engine/render3d/scene/ClipTransform3d.h"
#include "engine/render3d/scene/SceneCamera3d.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimer>
#include <QTransform>
#include <QVector4D>

#include <algorithm>
#include <cmath>

using namespace drift::appdetail;
namespace pl = drift::pilot;

namespace {

// Dafin's 3D scale (the models' default): 100 px is a metre. Only for what the menu says.
constexpr double kPxPerMetre = 100.0;

bool findClip(const QList<drift::Track> &tracks, const QString &id, int *trackIndex, int *clipIndex)
{
    if (id.isEmpty())
        return false;
    for (int t = 0; t < tracks.size(); ++t) {
        const QList<drift::Clip> &clips = tracks.at(t).clips;
        for (int c = 0; c < clips.size(); ++c) {
            if (clips.at(c).id == id) {
                *trackIndex = t;
                *clipIndex = c;
                return true;
            }
        }
    }
    return false;
}

// A clip a move can be about: anything drawn in the scene (not a camera, an adjustment, a sky or
// sound).
bool movable(const drift::Track &track, const drift::Clip &clip)
{
    return track.type != drift::TrackType::Audio && clip.type != drift::ClipType::Audio
           && clip.type != drift::ClipType::Adjustment && clip.type != drift::ClipType::Subtitle && !clip.sky;
}

pl::Vec3 fromQ(const QVector3D &v)
{
    return {double(v.x()), double(v.y()), double(v.z())};
}

// The catalogue's English strings and the planner's messages, through the translator.
QString moveText(const char *text)
{
    return QCoreApplication::translate("CameraMoves", text);
}

// The settings map read over the move's defaults.
pl::MoveSettings settingsFrom(const pl::MoveInfo &info, const QVariantMap &map)
{
    pl::MoveSettings s = pl::defaultMoveSettings(info.kind);
    const auto read = [&map](const char *key, double *value, double lo, double hi) {
        const QVariant v = map.value(QLatin1String(key));
        bool ok = false;
        const double d = v.toDouble(&ok);
        if (v.isValid() && ok && std::isfinite(d))
            *value = std::clamp(d, lo, hi);
    };
    // Clamped to the catalogue's range where the move lists the setting; generous bounds otherwise.
    const auto range = [&info](const char *key, double lo, double hi) {
        for (const pl::MoveParam &p : info.params) {
            if (qstrcmp(p.key, key) == 0)
                return std::pair<double, double>(p.min, p.max);
        }
        return std::pair<double, double>(lo, hi);
    };
    const auto readRanged = [&](const char *key, double *value, double lo, double hi) {
        const auto [a, b] = range(key, lo, hi);
        read(key, value, a, b);
    };
    readRanged("seconds", &s.seconds, 0.2, 60.0);
    readRanged("angle", &s.angle, 0.0, 1080.0);
    readRanged("travel", &s.travel, 0.0, 5.0);
    readRanged("rise", &s.rise, 0.0, 5.0);
    readRanged("tilt", &s.tilt, -89.0, 89.0);
    readRanged("amount", &s.amount, 0.0, 4.0);
    readRanged("metres", &s.metres, 0.0, 60.0);
    const QVariant side = map.value(QStringLiteral("side"));
    if (side.isValid()) {
        const QString word = side.toString().toLower();
        if (word == QLatin1String("left") || word == QLatin1String("down") || word == QLatin1String("out"))
            s.side = -1.0;
        else if (word == QLatin1String("right") || word == QLatin1String("up") || word == QLatin1String("in"))
            s.side = 1.0;
        else
            s.side = side.toDouble() < 0.0 ? -1.0 : 1.0;
    }
    if (map.contains(QStringLiteral("ease")))
        s.ease = pl::moveEaseFromName(map.value(QStringLiteral("ease")).toString().toStdString(), s.ease);
    return s;
}

} // namespace

// ---- The catalogue --------------------------------------------------------------------------------

QVariantList PreviewController::pilotMoveCatalogue() const
{
    QVariantList out;
    for (const pl::MoveInfo &info : pl::moveCatalogue()) {
        QVariantList params;
        for (const pl::MoveParam &p : info.params) {
            QVariantMap param{{QStringLiteral("key"), QString::fromLatin1(p.key)},
                              {QStringLiteral("label"), moveText(p.label)},
                              {QStringLiteral("min"), p.min},
                              {QStringLiteral("max"), p.max},
                              {QStringLiteral("value"), p.value},
                              {QStringLiteral("step"), p.step},
                              {QStringLiteral("unit"), QString::fromUtf8(p.unit)}};
            if (p.sideMinus && p.sidePlus) {
                param.insert(QStringLiteral("sideMinus"), moveText(p.sideMinus));
                param.insert(QStringLiteral("sidePlus"), moveText(p.sidePlus));
            }
            params.append(param);
        }
        out.append(QVariantMap{{QStringLiteral("id"), QString::fromLatin1(info.id)},
                               {QStringLiteral("name"), moveText(info.name)},
                               {QStringLiteral("group"), QString::fromLatin1(info.group)},
                               {QStringLiteral("blurb"), moveText(info.blurb)},
                               {QStringLiteral("subject"), info.subject},
                               {QStringLiteral("second"), info.second},
                               {QStringLiteral("route"), info.route},
                               {QStringLiteral("ease"), QString::fromLatin1(pl::moveEaseName(info.ease))},
                               {QStringLiteral("params"), params}});
    }
    return out;
}

// ---- Picking what a move is about -----------------------------------------------------------------

bool PreviewController::pilotWorldPointAt(double canvasX, double canvasY, pl::Vec3 *point, QString *clipId) const
{
    const QSizeF canvas = projectSize();
    const pl::CameraPose camera = pilotDisplayCamera();
    // A title, picture, video or model under the point: the spot on it (a model: its centre).
    for (const QVariant &item : clipsAtPlayhead(kCameraViewport)) {
        const QVariantMap box = item.toMap();
        if (box.value(QStringLiteral("kind")).toString() == QLatin1String("transform"))
            continue;
        const int t = box.value(QStringLiteral("track")).toInt();
        const int c = box.value(QStringLiteral("clip")).toInt();
        if (!m_app.isValidClipIndex(t, c))
            continue;
        const drift::Track &track = m_app.m_project.tracks().at(t);
        const drift::Clip &clip = track.clips.at(c);
        if (!movable(track, clip) || !boxContainsCanvasPoint(box, canvasX, canvasY))
            continue;
        pl::ObjectPose pose;
        if (!pilotObjectFromProject(clip.id, &pose))
            continue;
        pl::Vec3 at = pl::objectCentre(pose);
        if (clip.type != drift::ClipType::Model3d) {
            // The card is a plane: its projection is a homography of the unit square, whose inverse
            // gives the spot (as Stick onto finds it).
            const QMatrix4x4 m = pilotObjectToCanvas(pose);
            const QTransform toCanvas(m(0, 0), m(1, 0), m(3, 0), m(0, 1), m(1, 1), m(3, 1), m(0, 3), m(1, 3), m(3, 3));
            bool invertible = false;
            const QTransform fromCanvas = toCanvas.inverted(&invertible);
            if (invertible) {
                const QPointF uv = fromCanvas.map(QPointF(canvasX, canvasY));
                if (std::isfinite(uv.x()) && std::isfinite(uv.y()))
                    at = pl::objectPoint(pose, std::clamp(uv.x(), -1.0, 1.0), std::clamp(uv.y(), -1.0, 1.0));
            }
        }
        *point = at;
        if (clipId)
            *clipId = clip.id;
        return true;
    }
    // Empty picture: where the ray meets the canvas plane (z = 0, where flat clips sit), if it does
    // in front and not absurdly far; else a lens-length ahead.
    const pl::Vec3 one = pl::pointOnScreen(camera, canvasX, canvasY, canvas.width(), canvas.height(), 1.0);
    const pl::Vec3 dir{one.x - camera.eye.x, one.y - camera.eye.y, one.z - camera.eye.z};
    double depth = std::max(1.0, camera.zoom);
    if (std::abs(dir.z) > 1e-9) {
        const double d = -camera.eye.z / dir.z;
        if (d > 1.0 && d < 50.0 * std::max(1.0, camera.zoom))
            depth = d;
    }
    *point = pl::pointOnScreen(camera, canvasX, canvasY, canvas.width(), canvas.height(), depth);
    if (clipId)
        clipId->clear();
    return true;
}

bool PreviewController::pilotMovePick(const QString &what, double canvasX, double canvasY)
{
    pl::Vec3 point;
    QString clipId;
    if (!pilotWorldPointAt(canvasX, canvasY, &point, &clipId))
        return false;
    if (what == QLatin1String("route")) {
        m_moves.route.push_back(point);
        emit pilotMessage(tr("Route point %1 added. Click more, or Preview").arg(int(m_moves.route.size())));
        emit pilotChanged();
        return true;
    }
    MoveTarget target;
    if (!clipId.isEmpty()) {
        int t = -1;
        int c = -1;
        findClip(m_app.m_project.tracks(), clipId, &t, &c);
        const drift::Clip &clip = m_app.m_project.tracks().at(t).clips.at(c);
        target.kind = MoveTarget::Kind::Clip;
        target.clipId = clipId;
        const pl::Vec3 centre = fromQ(drift::clipLayoutCentreAt(clip, m_app.m_playheadUs, projectSize()));
        target.offset = {point.x - centre.x, point.y - centre.y, point.z - centre.z};
        target.name = clip.name.isEmpty() ? (clip.type == drift::ClipType::Text ? tr("Title") : tr("Clip")) : clip.name;
    } else {
        target.kind = MoveTarget::Kind::Point;
        target.point = point;
        target.name = tr("Point in the picture");
    }
    if (what == QLatin1String("second"))
        m_moves.second = target;
    else
        m_moves.subject = target;
    emit pilotMessage(what == QLatin1String("second") ? tr("Second subject: %1").arg(target.name)
                                                       : tr("Subject: %1").arg(target.name));
    emit pilotChanged();
    return true;
}

bool PreviewController::pilotMovePickClip(const QString &what, const QString &clipId)
{
    int t = -1;
    int c = -1;
    if (!findClip(m_app.m_project.tracks(), clipId, &t, &c))
        return false;
    const drift::Track &track = m_app.m_project.tracks().at(t);
    const drift::Clip &clip = track.clips.at(c);
    if (!movable(track, clip))
        return false;
    MoveTarget target;
    target.kind = MoveTarget::Kind::Clip;
    target.clipId = clipId;
    target.name = clip.name.isEmpty() ? tr("Clip") : clip.name;
    if (what == QLatin1String("second"))
        m_moves.second = target;
    else
        m_moves.subject = target;
    emit pilotChanged();
    return true;
}

void PreviewController::pilotMoveAddRoutePoint(double x, double y, double z)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return;
    m_moves.route.push_back({x, y, z});
    emit pilotChanged();
}

void PreviewController::pilotMoveClear(const QString &what)
{
    const bool all = what == QLatin1String("all");
    if (all || what == QLatin1String("subject"))
        m_moves.subject = MoveTarget();
    if (all || what == QLatin1String("second"))
        m_moves.second = MoveTarget();
    if (all || what == QLatin1String("route"))
        m_moves.route.clear();
    emit pilotChanged();
}

PreviewController::MoveTarget PreviewController::pilotMoveAutoSubject() const
{
    MoveTarget target;
    QString id = m_pilot.on ? m_pilot.targetClipId : QString();
    if (id.isEmpty())
        id = selectedClipId();
    int t = -1;
    int c = -1;
    if (!findClip(m_app.m_project.tracks(), id, &t, &c))
        return target;
    const drift::Track &track = m_app.m_project.tracks().at(t);
    const drift::Clip &clip = track.clips.at(c);
    if (!movable(track, clip) || !clip.containsTime(m_app.m_playheadUs))
        return target;
    target.kind = MoveTarget::Kind::Clip;
    target.clipId = id;
    target.name = clip.name.isEmpty() ? (clip.type == drift::ClipType::Text ? tr("Title") : tr("Clip")) : clip.name;
    return target;
}

std::function<pl::Vec3(double)> PreviewController::pilotMoveTargetFn(const MoveTarget &target, drift::TimeUs startUs) const
{
    if (target.kind == MoveTarget::Kind::Point) {
        const pl::Vec3 p = target.point;
        return [p](double) { return p; };
    }
    if (target.kind != MoveTarget::Kind::Clip)
        return {};
    int t = -1;
    int c = -1;
    if (!findClip(m_app.m_project.tracks(), target.clipId, &t, &c))
        return {};
    // A copy: the plan may outlive this edit. The clip is followed through its own keys.
    const drift::Clip clip = m_app.m_project.tracks().at(t).clips.at(c);
    const QSizeF canvas = projectSize();
    const pl::Vec3 offset = target.offset;
    return [clip, canvas, offset, startUs](double seconds) {
        const drift::TimeUs at = startUs + drift::TimeUs(std::llround(seconds * double(drift::kUsPerSecond)));
        const pl::Vec3 centre = fromQ(drift::clipLayoutCentreAt(clip, at, canvas));
        return pl::Vec3{centre.x + offset.x, centre.y + offset.y, centre.z + offset.z};
    };
}

pl::CameraPose PreviewController::pilotMoveStart() const
{
    // While a preview flies, the move still starts where the camera was before it.
    if (m_moves.previewing)
        return m_moves.savedCamera;
    if (m_pilot.on)
        return m_pilot.camera;
    return pilotStartPose();
}

// ---- Planning -------------------------------------------------------------------------------------

bool PreviewController::pilotMovePlanAt(const QString &id, const QVariantMap &settings, double seconds,
                                        pl::MovePlan *plan, QString *error) const
{
    const pl::MoveInfo *info = pl::moveInfo(id.toStdString());
    if (!info) {
        *error = tr("Unknown camera move: %1").arg(id);
        return false;
    }
    pl::MoveSettings s = settingsFrom(*info, settings);
    if (seconds > 0.0)
        s.seconds = seconds;
    const drift::TimeUs startUs = m_app.m_playheadUs;
    pl::MoveInput in;
    in.start = pilotMoveStart();
    in.frameHeight = projectSize().height();
    in.sampleRate = std::clamp(double(m_app.m_project.fps()) * 2.0, 30.0, 120.0);
    const MoveTarget subject = m_moves.subject.kind != MoveTarget::Kind::None ? m_moves.subject : pilotMoveAutoSubject();
    if (info->subject || info->second || info->route || info->kind == pl::MoveKind::DrawnPath)
        in.subject = pilotMoveTargetFn(subject, startUs);
    if (info->kind == pl::MoveKind::DrawnPath) {
        in.path = m_path.points;
        in.pathLook = pl::PathLook(m_path.look);
    }
    if (info->second)
        in.second = pilotMoveTargetFn(m_moves.second, startUs);
    if (info->route)
        in.route = m_moves.route;
    *plan = pl::planMove(info->kind, s, in);
    if (!plan->error.empty()) {
        *error = moveText(plan->error.c_str());
        return false;
    }
    return true;
}

QVariantMap PreviewController::pilotMovePlan(const QString &id, const QVariantMap &settings) const
{
    QVariantMap out{{QStringLiteral("ok"), false}};
    const pl::MoveInfo *info = pl::moveInfo(id.toStdString());
    const MoveTarget subject = m_moves.subject.kind != MoveTarget::Kind::None ? m_moves.subject : pilotMoveAutoSubject();
    out.insert(QStringLiteral("subjectName"), subject.kind == MoveTarget::Kind::None ? tr("Middle of the view")
                                                                                       : subject.name);
    out.insert(QStringLiteral("subjectPicked"), m_moves.subject.kind != MoveTarget::Kind::None);
    out.insert(QStringLiteral("secondName"), m_moves.second.kind == MoveTarget::Kind::None ? QString() : m_moves.second.name);
    out.insert(QStringLiteral("routeCount"), int(m_moves.route.size()));
    out.insert(QStringLiteral("previewing"), m_moves.previewing);

    const QSizeF canvas = projectSize();
    // As the preview shows it: the path editor's view, or the camera where the move starts.
    const pl::CameraPose display = pilotDisplayCamera();
    const QMatrix4x4 view = drift::cameraViewProjection(pilotSceneCamera(display), canvas);
    const auto project = [&view](const pl::Vec3 &p) {
        const QVector4D q = view * QVector4D(float(p.x), float(p.y), float(p.z), 1.f);
        const bool behind = q.w() <= 1e-3f;
        return QVariantMap{{QStringLiteral("x"), behind ? 0.0 : double(q.x() / q.w())},
                           {QStringLiteral("y"), behind ? 0.0 : double(q.y() / q.w())},
                           {QStringLiteral("behind"), behind}};
    };
    const drift::TimeUs startUs = m_app.m_playheadUs;
    if (auto fn = pilotMoveTargetFn(subject, startUs))
        out.insert(QStringLiteral("subject"), project(fn(0.0)));
    if (auto fn = pilotMoveTargetFn(m_moves.second, startUs))
        out.insert(QStringLiteral("second"), project(fn(0.0)));
    QVariantList route;
    for (const pl::Vec3 &p : m_moves.route)
        route.append(project(p));
    out.insert(QStringLiteral("route"), route);

    if (!info) {
        out.insert(QStringLiteral("error"), tr("Unknown camera move: %1").arg(id));
        return out;
    }
    pl::MovePlan plan;
    QString error;
    const bool planned = pilotMovePlanAt(id, settings, 0.0, &plan, &error);

    // Draw path: the points as handles, each with a short tick where the camera looks there, and
    // the start (the shot's camera) with its look.
    if (info->kind == pl::MoveKind::DrawnPath) {
        static const char *const looks[] = {"along", "subject", "fixed", "point"};
        const pl::CameraPose start = pilotMoveStart();
        const auto tip = [&](const pl::Vec3 &from, double yaw, double pitch) {
            const double reach = std::max(20.0, 0.05 * std::max(1.0, std::abs(pl::depthOf(display, from))));
            const pl::Vec3 dir = pl::lookDirection(yaw, pitch);
            return project({from.x + dir.x * reach, from.y + dir.y * reach, from.z + dir.z * reach});
        };
        QVariantList handles;
        for (size_t i = 0; i < m_path.points.size(); ++i) {
            const pl::PathPoint &p = m_path.points[i];
            QVariantMap h = project(p.at);
            h.insert(QStringLiteral("selected"), int(i) == m_path.selected);
            h.insert(QStringLiteral("own"), p.ownLook);
            h.insert(QStringLiteral("heightM"), (start.eye.y - p.at.y) / kPxPerMetre);
            // Where the camera looks as it passes: the point's own look, else the plan's there.
            double yaw = p.yaw;
            double pitch = p.pitch;
            if (!p.ownLook && planned && i < plan.pointTimesUs.size()) {
                const long long t = plan.pointTimesUs[i];
                const auto it = std::lower_bound(plan.samples.begin(), plan.samples.end(), t,
                                                 [](const pl::Sample &smp, long long v) { return smp.timeUs < v; });
                const pl::Sample &smp = it == plan.samples.end() ? plan.samples.back() : *it;
                yaw = smp.pose.yaw;
                pitch = smp.pose.pitch;
            }
            h.insert(QStringLiteral("yaw"), std::remainder(yaw, 360.0));
            h.insert(QStringLiteral("pitch"), pitch);
            const QVariantMap t = tip(p.at, yaw, pitch);
            h.insert(QStringLiteral("tipX"), t.value(QStringLiteral("x")));
            h.insert(QStringLiteral("tipY"), t.value(QStringLiteral("y")));
            h.insert(QStringLiteral("tipBehind"), t.value(QStringLiteral("behind")));
            handles.append(h);
        }
        out.insert(QStringLiteral("pathEdit"),
                   QVariantMap{{QStringLiteral("view"), m_path.view},
                               {QStringLiteral("look"), QString::fromLatin1(looks[std::clamp(m_path.look, 0, 3)])},
                               {QStringLiteral("selected"), m_path.selected},
                               {QStringLiteral("count"), int(m_path.points.size())},
                               {QStringLiteral("points"), handles},
                               {QStringLiteral("start"), project(start.eye)},
                               {QStringLiteral("startTip"), tip(start.eye, start.yaw, start.pitch)}});
    }
    if (!planned) {
        out.insert(QStringLiteral("error"), error);
        return out;
    }
    // The eye's path as the camera now sees it, about 120 points; points nearer than a twentieth of
    // the lens (the start, under the viewer) are left out, they only scribble.
    const pl::CameraPose from = display;
    const double nearest = std::max(1.0, from.zoom) * 0.05;
    QVariantList path;
    const size_t step = std::max<size_t>(1, plan.samples.size() / 120);
    for (size_t i = 0; i < plan.samples.size(); i += step) {
        const pl::Vec3 &e = plan.samples[i].pose.eye;
        if (pl::depthOf(from, e) < nearest) {
            path.append(QVariantMap{{QStringLiteral("behind"), true}});
            continue;
        }
        path.append(project(e));
    }
    if (!plan.samples.empty() && pl::depthOf(from, plan.samples.back().pose.eye) >= nearest)
        path.append(project(plan.samples.back().pose.eye));
    QVariantList keyDots;
    for (const pl::Sample &k : plan.keys) {
        if (pl::depthOf(from, k.pose.eye) >= nearest)
            keyDots.append(project(k.pose.eye));
    }
    out.insert(QStringLiteral("path"), path);
    out.insert(QStringLiteral("keyDots"), keyDots);

    // The two small views in the menu (from above, from the side), with the subjects and route
    // points marked, so a move the camera sees edge-on still reads.
    std::vector<pl::Vec3> marks;
    QStringList markKinds;
    // An FPV route with points flies through them, so its subject is not marked.
    if ((info->subject || info->second) && !(info->route && !m_moves.route.empty())) {
        if (auto fn = pilotMoveTargetFn(subject, startUs)) {
            marks.push_back(fn(0.0));
            markKinds.append(QStringLiteral("subject"));
        }
    }
    if (info->second) {
        if (auto fn = pilotMoveTargetFn(m_moves.second, startUs)) {
            marks.push_back(fn(0.0));
            markKinds.append(QStringLiteral("second"));
        }
    }
    if (info->route) {
        for (const pl::Vec3 &p : m_moves.route) {
            marks.push_back(p);
            markKinds.append(QStringLiteral("route"));
        }
    }
    // The map keeps the shot's own heading (up from above), whatever view is on screen.
    if (info->kind == pl::MoveKind::DrawnPath && m_path.look == int(pl::PathLook::Subject)) {
        if (auto fn = pilotMoveTargetFn(subject, startUs)) {
            marks.push_back(fn(0.0));
            markKinds.append(QStringLiteral("subject"));
        }
    }
    const pl::MoveMap map = pl::moveMap(plan, pilotMoveStart(), marks);
    const auto points = [](const std::vector<pl::MapPoint> &list) {
        QVariantList out;
        for (const pl::MapPoint &p : list)
            out.append(QVariantMap{{QStringLiteral("x"), p.x}, {QStringLiteral("y"), p.y}});
        return out;
    };
    const auto viewOf = [&](const pl::MoveMapView &v) {
        return QVariantMap{{QStringLiteral("path"), points(v.path)},
                           {QStringLiteral("keys"), points(v.keys)},
                           {QStringLiteral("marks"), points(v.marks)},
                           {QStringLiteral("start"), QVariantMap{{QStringLiteral("x"), v.start.x},
                                                                 {QStringLiteral("y"), v.start.y}}}};
    };
    out.insert(QStringLiteral("map"), QVariantMap{{QStringLiteral("top"), viewOf(map.top)},
                                                   {QStringLiteral("side"), viewOf(map.side)},
                                                   {QStringLiteral("markKinds"), markKinds}});
    out.insert(QStringLiteral("keys"), int(plan.keys.size()));
    out.insert(QStringLiteral("seconds"), plan.samples.empty() ? 0.0 : double(plan.samples.back().timeUs) / 1e6);
    out.insert(QStringLiteral("distanceM"), plan.distance / kPxPerMetre);
    out.insert(QStringLiteral("ok"), true);
    return out;
}

// ---- Preview --------------------------------------------------------------------------------------

void PreviewController::pilotMovePreview(const QString &id, const QVariantMap &settings)
{
    pilotMoveStopPreview();
    if (m_pilot.recording) {
        emit pilotMessage(tr("Stop recording the flight first"));
        return;
    }
    // The preview runs the playhead itself.
    if (m_app.playing())
        m_app.setPlaying(false);
    pl::MovePlan plan;
    QString error;
    if (!pilotMovePlanAt(id, settings, 0.0, &plan, &error)) {
        emit pilotMessage(error);
        return;
    }
    if (!m_pilot.on)
        setPilot(true);
    m_moves.samples = std::move(plan.samples);
    m_moves.savedCamera = m_pilot.camera;
    m_moves.savedDirty = m_pilot.cameraDirty;
    m_moves.fromUs = m_app.m_playheadUs;
    m_moves.startedMs = QDateTime::currentMSecsSinceEpoch();
    m_moves.previewing = true;
    if (!m_moves.timer) {
        m_moves.timer = new QTimer(this);
        m_moves.timer->setInterval(33);
        connect(m_moves.timer, &QTimer::timeout, this, [this] {
            if (!m_moves.previewing || m_moves.samples.empty() || !m_pilot.on) {
                pilotMoveStopPreview();
                return;
            }
            const long long elapsedUs = (QDateTime::currentMSecsSinceEpoch() - m_moves.startedMs) * 1000;
            const std::vector<pl::Sample> &s = m_moves.samples;
            if (elapsedUs >= s.back().timeUs) {
                pilotMoveStopPreview();
                return;
            }
            const auto it = std::upper_bound(s.begin(), s.end(), elapsedUs,
                                             [](long long t, const pl::Sample &smp) { return t < smp.timeUs; });
            const size_t i = size_t(std::max<std::ptrdiff_t>(1, it - s.begin()));
            m_pilot.camera = pl::interpolatePose(s[i - 1], s[std::min(i, s.size() - 1)], elapsedUs);
            m_pilot.cameraDirty = true;
            // The scene plays along, so a moving subject is seen moving.
            m_app.setPlayheadUs(m_moves.fromUs + drift::TimeUs(elapsedUs));
            pushPilot();
            emit pilotChanged();
        });
    }
    m_moves.timer->start();
    emit pilotChanged();
}

void PreviewController::pilotMoveStopPreview()
{
    if (!m_moves.previewing)
        return;
    m_moves.previewing = false;
    if (m_moves.timer)
        m_moves.timer->stop();
    m_moves.samples.clear();
    // Back where it was: the view, its unkeyed state and the playhead.
    m_pilot.camera = m_moves.savedCamera;
    m_pilot.cameraDirty = m_moves.savedDirty;
    m_app.setPlayheadUs(m_moves.fromUs);
    pushPilot();
    if (m_pilot.on)
        pilotSync();
    emit pilotChanged();
}

// ---- Writing --------------------------------------------------------------------------------------

QVariantMap PreviewController::pilotMoveApply(const QString &id, const QVariantMap &settings)
{
    QVariantMap out{{QStringLiteral("ok"), false}};
    const auto fail = [&](const QString &message) {
        out.insert(QStringLiteral("error"), message);
        emit pilotMessage(message);
        return out;
    };
    pilotMoveStopPreview();
    if (m_pilot.recording)
        return fail(tr("Stop recording the flight first"));
    const pl::MoveInfo *info = pl::moveInfo(id.toStdString());
    if (!info)
        return fail(tr("Unknown camera move: %1").arg(id));

    pl::MovePlan plan;
    QString error;
    if (!pilotMovePlanAt(id, settings, 0.0, &plan, &error))
        return fail(error);

    const QString selected = selectedClipId();
    const drift::Project before = m_app.m_project;
    const drift::TimeUs startUs = m_app.m_playheadUs;
    int t = -1;
    int c = -1;
    bool created = false;
    if (!pilotCameraClip(startUs, &t, &c)) {
        if (!pilotEnsureCamera(startUs, &t, &c)) {
            m_app.m_project = before;
            return fail(tr("No room for a camera at the playhead"));
        }
        created = true;
    }
    // The move fits inside the camera clip: when the clip ends sooner, the move is played faster to
    // end with it (never cut short), and that is said.
    const int fps = std::max(1, m_app.m_project.fps());
    const drift::TimeUs frame = drift::kUsPerSecond / fps;
    const drift::Clip &cameraClip = m_app.m_project.tracks().at(t).clips.at(c);
    const double room = double(cameraClip.timelineEnd() - frame - startUs) / double(drift::kUsPerSecond);
    const double wanted = plan.samples.empty() ? 0.0 : double(plan.samples.back().timeUs) / 1e6;
    bool fitted = false;
    if (wanted > room + 1e-6) {
        if (room < 0.2) {
            m_app.m_project = before;
            return fail(tr("The camera clip ends at the playhead: move the playhead back or lengthen the camera clip"));
        }
        if (!pilotMovePlanAt(id, settings, room, &plan, &error)) {
            m_app.m_project = before;
            return fail(error);
        }
        fitted = true;
    }
    const double seconds = plan.samples.empty() ? 0.0 : double(plan.samples.back().timeUs) / 1e6;

    // The move's own time is its own: the keys already there on what it writes go, so nothing old
    // pulls the path off course. Keys before and after it stay.
    {
        drift::Clip &clip = m_app.m_project.tracks()[t].clips[c];
        const drift::TimeUs relStart = startUs - clip.timelineStart;
        const drift::TimeUs relEnd = relStart + drift::TimeUs(std::llround(seconds * double(drift::kUsPerSecond)));
        const drift::TimeUs slack = drift::kUsPerSecond / 1000;
        QList<drift::KeyframeTrack<double> *> tracks{&clip.transformX, &clip.transformY, &clip.positionZ,
                                                      &clip.rotationX, &clip.rotationY};
        if (clip.aimAtTarget) {
            tracks.append(&clip.anchorX);
            tracks.append(&clip.anchorY);
            tracks.append(&clip.anchorZ);
        }
        if (plan.usesRoll)
            tracks.append(&clip.rotation);
        if (plan.usesLens)
            tracks.append(&clip.perspective);
        for (drift::KeyframeTrack<double> *track : tracks) {
            QList<drift::TimeUs> inside;
            for (auto it = track->keyframes().constBegin(); it != track->keyframes().constEnd(); ++it) {
                if (it.key() >= relStart - slack && it.key() <= relEnd + slack)
                    inside.append(it.key());
            }
            for (const drift::TimeUs at : inside)
                track->removeKeyframe(at);
        }
    }

    int written = 0;
    for (const pl::Sample &key : plan.keys) {
        const drift::TimeUs at = startUs + drift::TimeUs(key.timeUs);
        bool made = false;
        if (!pilotWriteCamera(at, key.pose, true, &made))
            continue;
        created = created || made;
        ++written;
        int kt = -1;
        int kc = -1;
        if (!pilotCameraClip(at, &kt, &kc))
            continue;
        drift::Clip &clip = m_app.m_project.tracks()[kt].clips[kc];
        const drift::TimeUs rel = qMax<drift::TimeUs>(0, at - clip.timelineStart);
        // pilotWriteCamera leaves the roll alone and keys the lens only where it changed: a bank and
        // a dolly zoom need every key.
        if (plan.usesRoll)
            writeKeyframeValue(clip.rotation, rel, key.pose.roll, true, true);
        if (plan.usesLens)
            writeKeyframeValue(clip.perspective, rel, key.pose.zoom, true, true);
    }
    if (written == 0) {
        m_app.m_project = before;
        return fail(tr("The move could not be written at the playhead"));
    }
    const QString name = moveText(info->name);
    const QString text = tr("Camera move: %1").arg(name);
    m_app.pushProjectEdit(before, text);
    m_app.finishEdit(text);
    if (created && !selected.isEmpty())
        m_app.selectClipById(selected);
    // The flown start is now keyed: the camera follows the keys again.
    m_pilot.cameraDirty = false;
    pushPilot();
    pilotSync();

    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("keys"), written);
    out.insert(QStringLiteral("seconds"), seconds);
    out.insert(QStringLiteral("fitted"), fitted);
    out.insert(QStringLiteral("start"), double(startUs) / double(drift::kUsPerSecond));
    out.insert(QStringLiteral("end"), double(startUs) / double(drift::kUsPerSecond) + seconds);
    out.insert(QStringLiteral("createdCamera"), created);

    // What happened, and what to watch for.
    QString message = tr("%1: %2 keys over %3 s. Play to watch it; every key can be moved like any other")
                          .arg(name)
                          .arg(written)
                          .arg(seconds, 0, 'f', 1);
    if (fitted)
        message += QLatin1Char(' ')
                   + tr("(sped up to fit the %1 s left in the camera clip)").arg(seconds, 0, 'f', 1);
    const drift::Clip &cam = m_app.m_project.tracks().at(t).clips.at(c);
    if (cam.cameraFollowAim && drift::cameraFollowTarget(cam, m_app.m_project.tracks()))
        message += QLatin1Char(' ') + tr("This camera keeps a clip in view (Follow), so its turns follow that clip instead");
    emit pilotMessage(message);
    return out;
}
