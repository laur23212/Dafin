#include "app/mcp/tools/McpReport.h"

#include "app/mcp/protocol/McpJson.h"
#include "core/base/Time.h"
#include "core/project/Project.h"
#include "engine/audio/analysis/LoudnessMeter.h"
#include "engine/decode/probe/MediaProbe.h"

#include <QHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace drift::mcp {
namespace {

// ---------------------------------------------------------------------------------------------
// Platforms

QList<PlatformSpec> buildPlatforms()
{
    // ffmpeg-skill _platforms.py (MIT), PLATFORMS as of 2026-10-30. Safe areas are the app's own
    // overlay on a phone; no app publishes pixel margins, so these are generous measurements.
    QList<PlatformSpec> k;
    PlatformSpec s;

    s = {};
    s.id = QStringLiteral("tiktok"); s.title = QStringLiteral("TikTok");
    s.aspects = {QStringLiteral("9:16"), QStringLiteral("1:1")}; s.minHeight = 1080; s.fpsMax = 60;
    s.codecs = {QStringLiteral("h264"), QStringLiteral("hevc")};
    s.maxDuration = 600; s.maxBytes = 4.0 * 1024 * 1024 * 1024;
    s.lufs = -14; s.lufsTol = 2.0; s.truePeak = -1.0; s.sdrOnly = true;
    s.safeTop = 0.125; s.safeBottom = 0.22; s.safeLeft = 0.06; s.safeRight = 0.17;
    k.append(s);

    s = {};
    s.id = QStringLiteral("reels"); s.title = QStringLiteral("Instagram Reels");
    s.aspects = {QStringLiteral("9:16"), QStringLiteral("4:5"), QStringLiteral("1:1")}; s.minHeight = 1080; s.fpsMax = 60;
    s.codecs = {QStringLiteral("h264"), QStringLiteral("hevc")};
    s.maxDuration = 90; s.maxBytes = 4.0 * 1024 * 1024 * 1024;
    s.lufs = -14; s.lufsTol = 2.0; s.truePeak = -1.0; s.sdrOnly = true;
    s.safeTop = 0.13; s.safeBottom = 0.22; s.safeLeft = 0.06; s.safeRight = 0.17;
    k.append(s);

    s = {};
    s.id = QStringLiteral("shorts"); s.title = QStringLiteral("YouTube Shorts");
    s.aspects = {QStringLiteral("9:16"), QStringLiteral("1:1")}; s.minHeight = 1080; s.fpsMax = 60;
    s.codecs = {QStringLiteral("h264"), QStringLiteral("hevc")};
    s.maxDuration = 180; s.maxBytes = 256.0 * 1024 * 1024 * 1024;
    s.lufs = -14; s.lufsTol = 2.0; s.truePeak = -1.0;
    s.safeTop = 0.15; s.safeBottom = 0.22; s.safeLeft = 0.05; s.safeRight = 0.15;
    k.append(s);

    s = {};
    s.id = QStringLiteral("youtube"); s.title = QStringLiteral("YouTube");
    s.aspects = {QStringLiteral("16:9"), QStringLiteral("9:16"), QStringLiteral("1:1"), QStringLiteral("4:3")};
    s.minHeight = 720; s.fpsMax = 60;
    s.codecs = {QStringLiteral("h264"), QStringLiteral("hevc"), QStringLiteral("prores"), QStringLiteral("av1"),
                QStringLiteral("vp9")};
    s.maxDuration = 12 * 3600; s.maxBytes = 256.0 * 1024 * 1024 * 1024;
    s.lufs = -14; s.lufsTol = 2.0; s.truePeak = -1.0;
    s.safeTop = s.safeBottom = s.safeLeft = s.safeRight = 0.05;
    k.append(s);

    s = {};
    s.id = QStringLiteral("podcast"); s.title = QStringLiteral("Podcast (audio)");
    s.lufs = -16; s.lufsTol = 1.0; s.truePeak = -1.0;
    k.append(s);

    s = {};
    s.id = QStringLiteral("broadcast"); s.title = QStringLiteral("Broadcast (EBU R128)");
    s.aspects = {QStringLiteral("16:9")}; s.minHeight = 1080; s.fpsMax = 60;
    s.codecs = {QStringLiteral("prores"), QStringLiteral("dnxhd"), QStringLiteral("h264"), QStringLiteral("hevc"),
                QStringLiteral("mpeg2video")};
    s.lufs = -23; s.lufsTol = 1.0; s.truePeak = -1.0;
    s.safeTop = s.safeBottom = s.safeLeft = s.safeRight = 0.05;
    k.append(s);
    return k;
}

const QList<PlatformSpec> &platforms()
{
    static const QList<PlatformSpec> k = buildPlatforms();
    return k;
}

// ---------------------------------------------------------------------------------------------
// Shared helpers

double sec(TimeUs us)
{
    return usToSeconds(us);
}

double r3(double v)
{
    return std::round(v * 1000.0) / 1000.0;
}

struct Finding
{
    QString severity; // fail, warn, info
    QString check;
    double at = -1.0;
    double end = -1.0;
    QString detail;
    QString fix;
};

int severityRank(const QString &s)
{
    return s == QLatin1String("fail") ? 0 : (s == QLatin1String("warn") ? 1 : 2);
}

QJsonObject findingJson(const Finding &f)
{
    QJsonObject o{{QStringLiteral("severity"), f.severity},
                  {QStringLiteral("check"), f.check},
                  {QStringLiteral("detail"), f.detail}};
    if (f.at >= 0)
        o.insert(QStringLiteral("at"), r3(f.at));
    if (f.end >= 0)
        o.insert(QStringLiteral("end"), r3(f.end));
    if (!f.fix.isEmpty())
        o.insert(QStringLiteral("fix"), f.fix);
    return o;
}

// Fail first, then warnings, then notes; within one severity in timeline order.
void writeFindings(QJsonObject *out, QList<Finding> findings, int limit)
{
    std::stable_sort(findings.begin(), findings.end(), [](const Finding &a, const Finding &b) {
        const int ra = severityRank(a.severity), rb = severityRank(b.severity);
        if (ra != rb)
            return ra < rb;
        return a.at < b.at;
    });
    int fails = 0, warns = 0, infos = 0;
    for (const Finding &f : std::as_const(findings)) {
        if (f.severity == QLatin1String("fail"))
            ++fails;
        else if (f.severity == QLatin1String("warn"))
            ++warns;
        else
            ++infos;
    }
    QJsonArray rows;
    const int keep = qMax(1, limit);
    for (int i = 0; i < findings.size() && i < keep; ++i)
        rows.append(findingJson(findings.at(i)));
    out->insert(QStringLiteral("findings"), rows);
    out->insert(QStringLiteral("counts"), QJsonObject{{QStringLiteral("fail"), fails},
                                                      {QStringLiteral("warn"), warns},
                                                      {QStringLiteral("info"), infos}});
    if (findings.size() > keep)
        out->insert(QStringLiteral("truncated"), static_cast<int>(findings.size() - keep));
    out->insert(QStringLiteral("verdict"),
                fails > 0 ? QStringLiteral("fail") : (warns > 0 ? QStringLiteral("warn") : QStringLiteral("pass")));
}

// Merges the findings already in the report (written with no limit) with `more` and rewrites
// the summary with the caller's limit.
void appendFindings(QJsonObject *report, const QList<Finding> &more, int limit)
{
    QList<Finding> all;
    for (const QJsonValue &v : report->value(QStringLiteral("findings")).toArray()) {
        const QJsonObject o = v.toObject();
        Finding f;
        f.severity = o.value(QStringLiteral("severity")).toString();
        f.check = o.value(QStringLiteral("check")).toString();
        f.at = o.value(QStringLiteral("at")).toDouble(-1.0);
        f.end = o.value(QStringLiteral("end")).toDouble(-1.0);
        f.detail = o.value(QStringLiteral("detail")).toString();
        f.fix = o.value(QStringLiteral("fix")).toString();
        all.append(f);
    }
    all.append(more);
    report->remove(QStringLiteral("truncated"));
    writeFindings(report, all, limit);
}

bool isPicture(ClipType t)
{
    switch (t) {
    case ClipType::Video:
    case ClipType::Image:
    case ClipType::Composite:
    case ClipType::Scene:
    case ClipType::Vector:
    case ClipType::Model3d:
    case ClipType::Pdf:
        return true;
    default:
        return false;
    }
}

// Something that puts pixels on screen: pictures plus text and shapes. Not audio, subtitles
// (an overlay on whatever is under them) or adjustments.
bool isVisible(ClipType t)
{
    return isPicture(t) || t == ClipType::Text || t == ClipType::Shape;
}

bool isBaseCandidate(ClipType t)
{
    return t == ClipType::Video || t == ClipType::Image || t == ClipType::Composite || t == ClipType::Scene;
}

struct Rect
{
    double x = 0, y = 0, w = 0, h = 0;
};

Rect clipRect(const Clip &clip, int canvasW, int canvasH)
{
    const TimeUs mid = clip.timelineDuration / 2;
    Rect r;
    r.x = clip.transformX.isEmpty() ? 0.0 : clip.transformX.evaluateAt(mid);
    r.y = clip.transformY.isEmpty() ? 0.0 : clip.transformY.evaluateAt(mid);
    r.w = clip.transformW.isEmpty() ? canvasW : clip.transformW.evaluateAt(mid);
    r.h = clip.transformH.isEmpty() ? canvasH : clip.transformH.evaluateAt(mid);
    return r;
}

double clipOpacity(const Clip &clip)
{
    return clip.opacity.isEmpty() ? 1.0 : clip.opacity.evaluateAt(clip.timelineDuration / 2);
}

// Covers at least 90 % of the canvas at full or near-full opacity.
bool coversFrame(const Clip &clip, int canvasW, int canvasH)
{
    if (canvasW <= 0 || canvasH <= 0)
        return true;
    const Rect r = clipRect(clip, canvasW, canvasH);
    const double x0 = qMax(0.0, r.x), y0 = qMax(0.0, r.y);
    const double x1 = qMin<double>(canvasW, r.x + r.w), y1 = qMin<double>(canvasH, r.y + r.h);
    const double area = qMax(0.0, x1 - x0) * qMax(0.0, y1 - y0);
    return area >= 0.9 * canvasW * canvasH && clipOpacity(clip) >= 0.9;
}

using Span = QPair<double, double>;

QList<Span> unionSpans(QList<Span> spans)
{
    std::sort(spans.begin(), spans.end());
    QList<Span> out;
    for (const Span &s : std::as_const(spans)) {
        if (s.second <= s.first)
            continue;
        if (!out.isEmpty() && s.first <= out.last().second + 1e-9)
            out.last().second = qMax(out.last().second, s.second);
        else
            out.append(s);
    }
    return out;
}

double spanTotal(const QList<Span> &spans)
{
    double t = 0;
    for (const Span &s : spans)
        t += s.second - s.first;
    return t;
}

// Overlap of a union list with [a, b).
double overlap(const QList<Span> &spans, double a, double b)
{
    double t = 0;
    for (const Span &s : spans)
        t += qMax(0.0, qMin(b, s.second) - qMax(a, s.first));
    return t;
}

QString timeLabel(double s)
{
    const int m = static_cast<int>(s / 60.0);
    const double rest = s - m * 60.0;
    return QStringLiteral("%1:%2").arg(m).arg(rest, 5, 'f', 2, QLatin1Char('0'));
}

bool clipAudible(const Project &project, const Clip &clip)
{
    if (clip.type == ClipType::Audio)
        return true;
    if (clip.type != ClipType::Video || clip.suppressEmbeddedAudio)
        return false;
    const MediaAsset *asset = project.asset(clip.assetId);
    return !asset || !asset->hasAudioKnown || asset->hasAudio;
}

int wordCount(const QString &text)
{
    static const QRegularExpression ws(QStringLiteral("\\s+"));
    return text.split(ws, Qt::SkipEmptyParts).size();
}

double reduceAspectDistance(int w, int h, const QString &aspect)
{
    const QStringList parts = aspect.split(QLatin1Char(':'));
    if (parts.size() != 2 || w <= 0 || h <= 0)
        return 1e9;
    const double want = parts.at(0).toDouble() / qMax(1e-9, parts.at(1).toDouble());
    const double have = static_cast<double>(w) / h;
    return std::abs(have - want) / want;
}

// Caption limits: Netflix's timed-text style guide (42 characters a line, 2 lines, 20 characters
// a second for adult programmes, 5/6 s minimum). Broadcast conventions, not platform rules.
constexpr double kMaxCps = 20.0;
constexpr int kMaxLineChars = 42;
constexpr int kMaxLines = 2;
constexpr double kMinCaptionSeconds = 5.0 / 6.0;

} // namespace

const PlatformSpec *platformSpec(const QString &id)
{
    QString key = id.trimmed().toLower();
    if (key == QLatin1String("youtube-shorts") || key == QLatin1String("yt-shorts"))
        key = QStringLiteral("shorts");
    if (key == QLatin1String("instagram") || key == QLatin1String("ig"))
        key = QStringLiteral("reels");
    if (key == QLatin1String("ebu") || key == QLatin1String("r128"))
        key = QStringLiteral("broadcast");
    for (const PlatformSpec &p : platforms()) {
        if (p.id == key)
            return &p;
    }
    return nullptr;
}

QStringList platformIds()
{
    QStringList ids;
    for (const PlatformSpec &p : platforms())
        ids.append(p.id);
    return ids;
}

// ---------------------------------------------------------------------------------------------
// Hard audio cuts

QList<HardAudioCut> findHardAudioCuts(const Project &project, double a, double b)
{
    QList<HardAudioCut> out;
    const QList<Track> &tracks = project.tracks();
    const double frame = 1.0 / qMax(1, project.fps());
    for (int ti = 0; ti < tracks.size(); ++ti) {
        const Track &t = tracks.at(ti);
        if (t.muted || !(t.type == TrackType::Video || t.type == TrackType::Audio))
            continue;
        QList<const Clip *> row;
        for (const Clip &c : t.clips)
            if (sec(c.timelineEnd()) > a && sec(c.timelineStart) < b && clipAudible(project, c))
                row.append(&c);
        std::sort(row.begin(), row.end(),
                  [](const Clip *x, const Clip *y) { return x->timelineStart < y->timelineStart; });
        QSet<QString> crossed;
        for (const Transition &tr : t.transitions)
            crossed.insert(tr.fromClipId + QLatin1Char('>') + tr.toClipId);
        for (int i = 1; i < row.size(); ++i) {
            const Clip &p = *row.at(i - 1);
            const Clip &n = *row.at(i);
            if (std::abs(sec(n.timelineStart) - sec(p.timelineEnd())) > frame + 1e-6)
                continue;
            if (crossed.contains(p.id + QLatin1Char('>') + n.id))
                continue;
            const bool continuous = p.assetId == n.assetId && !p.reverse && !n.reverse
                                    && qFuzzyCompare(p.effectiveSpeed(), n.effectiveSpeed())
                                    && std::abs(sec(n.srcIn - p.srcOut)) <= frame + 1e-6;
            if (continuous)
                continue;
            const bool fadedOut = p.audioFadeOutUs > 0 || (p.type == ClipType::Audio && p.fadeOutUs > 0);
            const bool fadedIn = n.audioFadeInUs > 0 || (n.type == ClipType::Audio && n.fadeInUs > 0);
            if (fadedOut || fadedIn)
                continue;
            out.append({ti, p.id, n.id, sec(n.timelineStart)});
        }
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// edit_report

QJsonObject editReport(const Project &project, const EditReportOptions &options)
{
    const QList<Track> &tracks = project.tracks();
    const int canvasW = project.width();
    const int canvasH = project.height();
    const double fps = qMax(1, project.fps());
    const double frame = 1.0 / fps;

    double timelineEnd = 0;
    for (const Track &t : tracks)
        for (const Clip &c : t.clips)
            timelineEnd = qMax(timelineEnd, sec(c.timelineEnd()));
    const double a = qMax(0.0, options.start);
    const double b = options.end < 0 ? timelineEnd : options.end;
    const double length = qMax(0.0, b - a);
    const PlatformSpec *spec = options.platform.isEmpty() ? nullptr : platformSpec(options.platform);

    QJsonObject out{{QStringLiteral("start"), r3(a)},
                    {QStringLiteral("end"), r3(b)},
                    {QStringLiteral("duration"), r3(length)},
                    {QStringLiteral("fps"), project.fps()},
                    {QStringLiteral("canvas"), QJsonArray{canvasW, canvasH}}};
    if (spec)
        out.insert(QStringLiteral("platform"), spec->id);
    QList<Finding> findings;
    if (length <= 0.0) {
        out.insert(QStringLiteral("no_range"), true);
        writeFindings(&out, findings, options.limit);
        return ok(out);
    }
    const double minutes = length / 60.0;
    auto inRange = [&](const Clip &c) { return sec(c.timelineEnd()) > a && sec(c.timelineStart) < b; };
    auto clipped = [&](const Clip &c) {
        return Span{qMax(a, sec(c.timelineStart)), qMin(b, sec(c.timelineEnd()))};
    };

    // The bottom picture track: in a talking head the speaker, in most edits the A-roll.
    int base = -1;
    for (int i = tracks.size() - 1; i >= 0 && base < 0; --i) {
        const Track &t = tracks.at(i);
        if (t.type != TrackType::Video || t.hidden)
            continue;
        for (const Clip &c : t.clips) {
            if (isBaseCandidate(c.type) && inRange(c)) {
                base = i;
                break;
            }
        }
    }

    // --- Shots on the base track
    QList<const Clip *> shots;
    if (base >= 0) {
        for (const Clip &c : tracks.at(base).clips)
            if (isPicture(c.type) && inRange(c))
                shots.append(&c);
        std::sort(shots.begin(), shots.end(),
                  [](const Clip *x, const Clip *y) { return x->timelineStart < y->timelineStart; });
    }
    QList<double> lengths;
    int cuts = 0;
    double longest = 0, longestAt = 0;
    for (int i = 0; i < shots.size(); ++i) {
        const Span s = clipped(*shots.at(i));
        const double len = s.second - s.first;
        lengths.append(len);
        if (len > longest) {
            longest = len;
            longestAt = s.first;
        }
        if (i > 0 && std::abs(sec(shots.at(i)->timelineStart) - sec(shots.at(i - 1)->timelineEnd())) <= frame + 1e-6)
            ++cuts;
    }
    QJsonObject shotJson{{QStringLiteral("track"), base},
                         {QStringLiteral("n"), static_cast<int>(shots.size())},
                         {QStringLiteral("cuts"), cuts},
                         {QStringLiteral("cuts_per_min"), r3(cuts / minutes)}};
    if (!lengths.isEmpty()) {
        QList<double> sorted = lengths;
        std::sort(sorted.begin(), sorted.end());
        const double median = sorted.size() % 2 ? sorted.at(sorted.size() / 2)
                                                : (sorted.at(sorted.size() / 2 - 1) + sorted.at(sorted.size() / 2)) / 2.0;
        shotJson.insert(QStringLiteral("min"), r3(sorted.first()));
        shotJson.insert(QStringLiteral("median"), r3(median));
        shotJson.insert(QStringLiteral("max"), r3(sorted.last()));
        shotJson.insert(QStringLiteral("longest_at"), r3(longestAt));
    }
    out.insert(QStringLiteral("shots"), shotJson);

    // --- Flash frames: any visible clip shorter than 3 frames.
    int flashes = 0;
    for (int ti = 0; ti < tracks.size(); ++ti) {
        const Track &t = tracks.at(ti);
        if (t.hidden || t.type == TrackType::Audio || t.type == TrackType::Adjustment)
            continue;
        for (const Clip &c : t.clips) {
            if (!isVisible(c.type) || !inRange(c))
                continue;
            const double d = sec(c.timelineDuration);
            if (d < 3.0 * frame - 1e-6) {
                ++flashes;
                findings.append({QStringLiteral("fail"), QStringLiteral("flash_frame"), sec(c.timelineStart),
                                 sec(c.timelineEnd()),
                                 QStringLiteral("\"%1\" on track %2 lasts %3 frame(s): it flashes on screen")
                                     .arg(c.name.isEmpty() ? c.id : c.name).arg(ti)
                                     .arg(qRound(d * fps)),
                                 QStringLiteral("delete_clip, or extend it with set_duration")});
            }
        }
    }

    // --- Empty stretches: no picture, text or shape anywhere.
    QList<Span> covered;
    for (const Track &t : tracks) {
        if (t.hidden || t.type == TrackType::Audio || t.type == TrackType::Adjustment
            || t.type == TrackType::Subtitle)
            continue;
        for (const Clip &c : t.clips)
            if (isVisible(c.type) && inRange(c))
                covered.append(clipped(c));
    }
    covered = unionSpans(covered);
    QJsonArray gaps;
    double cursor = a;
    auto addGap = [&](double g0, double g1) {
        const double d = g1 - g0;
        if (d < frame - 1e-6)
            return;
        gaps.append(QJsonObject{{QStringLiteral("start"), r3(g0)}, {QStringLiteral("end"), r3(g1)},
                                {QStringLiteral("frames"), qRound(d * fps)}});
        const bool tiny = d < 0.25;
        findings.append({tiny ? QStringLiteral("fail") : QStringLiteral("warn"), QStringLiteral("empty_frame"), g0, g1,
                         tiny ? QStringLiteral("%1 frame(s) with nothing on screen between clips: reads as a black flash")
                                    .arg(qRound(d * fps))
                              : QStringLiteral("%1 s with nothing on screen (the background shows)").arg(r3(d)),
                         tiny ? QStringLiteral("close the gap (move_clip or ripple)")
                              : QStringLiteral("intended? otherwise fill it or close it")});
    };
    for (const Span &s : std::as_const(covered)) {
        if (s.first > cursor)
            addGap(cursor, s.first);
        cursor = qMax(cursor, s.second);
    }
    if (cursor < b)
        addGap(cursor, b);
    out.insert(QStringLiteral("empty"), gaps);

    // --- Inserts above the base track and how much of the base stays visible.
    QJsonObject insertJson;
    if (base >= 0) {
        int inserts = 0, fullFrame = 0;
        QList<Span> hiding;
        for (int ti = 0; ti < base; ++ti) {
            const Track &t = tracks.at(ti);
            if (t.hidden || t.type != TrackType::Video)
                continue;
            for (const Clip &c : t.clips) {
                if (!isPicture(c.type) || !inRange(c))
                    continue;
                ++inserts;
                if (coversFrame(c, canvasW, canvasH)) {
                    ++fullFrame;
                    hiding.append(clipped(c));
                }
            }
        }
        hiding = unionSpans(hiding);
        QList<Span> baseSpans;
        for (const Clip *c : std::as_const(shots))
            baseSpans.append(clipped(*c));
        baseSpans = unionSpans(baseSpans);
        double hidden = 0;
        for (const Span &s : std::as_const(baseSpans))
            hidden += overlap(hiding, s.first, s.second);
        const double visible = qMax(0.0, spanTotal(baseSpans) - hidden);
        insertJson = {{QStringLiteral("n"), inserts},
                      {QStringLiteral("per_min"), r3(inserts / minutes)},
                      {QStringLiteral("full_frame"), fullFrame},
                      {QStringLiteral("base_visible"), r3(visible / length)}};
        out.insert(QStringLiteral("inserts"), insertJson);
    }

    // --- Hard audio cuts (see findHardAudioCuts).
    const QList<HardAudioCut> hard = findHardAudioCuts(project, a, b);
    for (const HardAudioCut &cut : hard)
        findings.append({QStringLiteral("warn"), QStringLiteral("hard_audio_cut"), cut.at, -1.0,
                         QStringLiteral("Audio cut with no fade on track %1 at %2: can click or pop")
                             .arg(cut.track).arg(timeLabel(cut.at)),
                         QStringLiteral("declick_cuts (10-30 ms audio-only fades), or a crossfade")});
    out.insert(QStringLiteral("hard_audio_cuts"), static_cast<int>(hard.size()));

    // --- Jump cuts: the same source on both sides of a cut, picked up later, at the same framing.
    // A style in fast talking-head edits; a punch-in (a tighter crop on one side) makes it read
    // as intended, as editors do.
    int jumps = 0, jumpsSameFrame = 0;
    for (int i = 1; i < shots.size(); ++i) {
        const Clip &p = *shots.at(i - 1);
        const Clip &n = *shots.at(i);
        if (p.assetId.isEmpty() || p.assetId != n.assetId
            || std::abs(sec(n.timelineStart) - sec(p.timelineEnd())) > frame + 1e-6)
            continue;
        if (std::abs(sec(n.srcIn - p.srcOut)) <= frame + 1e-6)
            continue; // the source simply continues: a split, not a cut
        ++jumps;
        const Rect rp = clipRect(p, canvasW, canvasH), rn = clipRect(n, canvasW, canvasH);
        const bool sameFrame = std::abs(rp.w - rn.w) <= 0.03 * qMax(1.0, rp.w)
                               && std::abs(rp.x - rn.x) <= 0.03 * qMax(1.0, rp.w)
                               && std::abs(rp.y - rn.y) <= 0.03 * qMax(1.0, rp.h);
        if (sameFrame) {
            ++jumpsSameFrame;
            findings.append({QStringLiteral("info"), QStringLiteral("jump_cut"), sec(n.timelineStart), -1.0,
                             QStringLiteral("Jump cut at %1 with the same framing on both sides").arg(timeLabel(sec(n.timelineStart))),
                             QStringLiteral("intended? a 10-20 % punch-in on one side (set_transform), or a cutaway over it")});
        }
    }
    shotJson.insert(QStringLiteral("jump_cuts"), jumps);
    shotJson.insert(QStringLiteral("jump_cuts_same_framing"), jumpsSameFrame);
    out.insert(QStringLiteral("shots"), shotJson);

    // --- Captions and text: reading speed, line length, safe area.
    int captionN = 0, tooFast = 0, tooLong = 0, tooShort = 0, unsafe = 0;
    double cpsSum = 0;
    auto checkText = [&](const QString &raw, double t0, double t1, int track, const Clip &owner, bool isCue) {
        const QString text = raw.trimmed();
        if (text.isEmpty() || t1 <= a || t0 >= b)
            return;
        ++captionN;
        const double d = qMax(1e-3, t1 - t0);
        const QStringList lines = text.split(QLatin1Char('\n'));
        int chars = 0, longestLine = 0;
        for (const QString &l : lines) {
            chars += l.trimmed().size();
            longestLine = qMax(longestLine, static_cast<int>(l.trimmed().size()));
        }
        const double cps = chars / d;
        cpsSum += cps;
        const QString shortText = text.left(40).replace(QLatin1Char('\n'), QLatin1Char(' '));
        if (cps > kMaxCps) {
            ++tooFast;
            findings.append({QStringLiteral("warn"), QStringLiteral("caption_speed"), t0, t1,
                             QStringLiteral("\"%1\" needs %2 characters a second to read (limit %3)")
                                 .arg(shortText).arg(r3(cps)).arg(kMaxCps),
                             QStringLiteral("shorten the text or hold it longer")});
        }
        if (longestLine > kMaxLineChars || lines.size() > kMaxLines) {
            ++tooLong;
            findings.append({QStringLiteral("warn"), QStringLiteral("caption_length"), t0, t1,
                             QStringLiteral("\"%1\": %2 line(s), longest %3 characters (limits %4 lines, %5 characters)")
                                 .arg(shortText).arg(lines.size()).arg(longestLine).arg(kMaxLines).arg(kMaxLineChars),
                             QStringLiteral("split the cue or break the line")});
        }
        if (isCue && d < kMinCaptionSeconds && wordCount(text) > 3) {
            ++tooShort;
            findings.append({QStringLiteral("warn"), QStringLiteral("caption_duration"), t0, t1,
                             QStringLiteral("\"%1\" is on screen %2 s, under 5/6 s for a full line").arg(shortText).arg(r3(d)),
                             QStringLiteral("merge with the next cue or hold it longer")});
        }
        // Safe area: only a box the user or agent placed; the default box is the whole canvas.
        if (spec && !owner.transformW.isEmpty() && canvasW > 0 && canvasH > 0) {
            const Rect r = clipRect(owner, canvasW, canvasH);
            QStringList edges;
            if (spec->safeTop > 0 && r.y < spec->safeTop * canvasH)
                edges << QStringLiteral("top");
            if (spec->safeBottom > 0 && r.y + r.h > (1.0 - spec->safeBottom) * canvasH)
                edges << QStringLiteral("bottom");
            if (spec->safeLeft > 0 && r.x < spec->safeLeft * canvasW)
                edges << QStringLiteral("left");
            if (spec->safeRight > 0 && r.x + r.w > (1.0 - spec->safeRight) * canvasW)
                edges << QStringLiteral("right");
            if (!edges.isEmpty()) {
                ++unsafe;
                findings.append({QStringLiteral("warn"), QStringLiteral("safe_area"), t0, t1,
                                 QStringLiteral("Text box on track %1 reaches the %2 edge %3 covers with its own buttons and captions (box, not the drawn letters)")
                                     .arg(track).arg(spec->title, edges.join(QStringLiteral(", "))),
                                 QStringLiteral("move or shrink the box (set_transform); check with capture")});
            }
        }
    };
    for (int ti = 0; ti < tracks.size(); ++ti) {
        const Track &t = tracks.at(ti);
        if (t.hidden)
            continue;
        for (const Clip &c : t.clips) {
            if (!inRange(c))
                continue;
            if (c.type == ClipType::Subtitle) {
                for (const SubtitleCue &cue : c.subtitleCues)
                    checkText(cue.text, sec(c.timelineStart + cue.startUs), sec(c.timelineStart + cue.endUs), ti, c, true);
            } else if (c.type == ClipType::Text) {
                checkText(c.textContent, sec(c.timelineStart), sec(c.timelineEnd()), ti, c, false);
            }
        }
    }
    QJsonObject captionJson{{QStringLiteral("n"), captionN},
                            {QStringLiteral("too_fast"), tooFast},
                            {QStringLiteral("too_long"), tooLong},
                            {QStringLiteral("too_short"), tooShort}};
    if (captionN > 0)
        captionJson.insert(QStringLiteral("mean_cps"), r3(cpsSum / captionN));
    if (spec)
        captionJson.insert(QStringLiteral("outside_safe"), unsafe);
    out.insert(QStringLiteral("captions"), captionJson);

    QJsonObject limits{{QStringLiteral("flash_frame"), QStringLiteral("a visible clip under 3 frames")},
                       {QStringLiteral("empty_frame"), QStringLiteral("nothing on screen for a frame or more; under 0.25 s is a fail")},
                       {QStringLiteral("caption"), QStringLiteral("Netflix timed-text guide: %1 cps, %2 characters a line, %3 lines, 5/6 s for a line over 3 words")
                                                       .arg(kMaxCps).arg(kMaxLineChars).arg(kMaxLines)},
                       {QStringLiteral("base_visible"), QStringLiteral("share of the range where the bottom picture track is not hidden by a clip covering 90 % of the canvas")}};
    if (spec)
        limits.insert(QStringLiteral("safe_area"),
                      QStringLiteral("%1: top %2, bottom %3, left %4, right %5 of the frame (ffmpeg-skill table, MIT, as of 2026-10-30)")
                          .arg(spec->title).arg(spec->safeTop).arg(spec->safeBottom).arg(spec->safeLeft).arg(spec->safeRight));
    out.insert(QStringLiteral("basis"), limits);
    Q_UNUSED(flashes);
    writeFindings(&out, findings, options.limit);
    return ok(out);
}

void limitFindings(QJsonObject *report, int limit)
{
    appendFindings(report, {}, limit);
}

void mergeLoudnessFindings(QJsonObject *report, const LoudnessReport &loudness, const PlatformSpec *spec, int limit)
{
    QJsonObject audio;
    QList<Finding> more;
    const double a = report->value(QStringLiteral("start")).toDouble();
    if (!loudness.ok) {
        audio.insert(QStringLiteral("measured"), false);
        report->insert(QStringLiteral("audio"), audio);
        appendFindings(report, {}, limit);
        return;
    }
    audio.insert(QStringLiteral("measured"), true);
    if (loudness.hasIntegrated)
        audio.insert(QStringLiteral("lufs"), r3(loudness.integratedLufs));
    if (loudness.hasTruePeak)
        audio.insert(QStringLiteral("true_peak_db"), r3(loudness.truePeakDb));
    if (loudness.hasLra)
        audio.insert(QStringLiteral("lra"), r3(loudness.lraLu));
    audio.insert(QStringLiteral("clipped_samples"), static_cast<double>(loudness.clippedSamples));
    audio.insert(QStringLiteral("dropouts"), static_cast<int>(loudness.gaps.size()));
    if (!loudness.hasTruePeak) {
        more.append({QStringLiteral("warn"), QStringLiteral("silent_mix"), -1, -1,
                     QStringLiteral("The mix is silent over the range"), QString()});
    }
    const double tpCeiling = spec ? spec->truePeak : -1.0;
    if (loudness.hasTruePeak && loudness.truePeakDb > tpCeiling + 0.1)
        more.append({QStringLiteral("fail"), QStringLiteral("true_peak"), -1, -1,
                     QStringLiteral("True peak %1 dBTP is above %2 dBTP: lossy encoding can clip it")
                         .arg(r3(loudness.truePeakDb)).arg(tpCeiling),
                     QStringLiteral("lower the master or add a limiter (add_audio_effect)")});
    if (loudness.clippedSamples > 0)
        more.append({QStringLiteral("warn"), QStringLiteral("clipping"), -1, -1,
                     QStringLiteral("%1 samples at full scale in the mix").arg(loudness.clippedSamples),
                     QStringLiteral("find the loud clip with audio_measure on clips and lower it")});
    if (spec && loudness.hasIntegrated && spec->lufs != 0
        && std::abs(loudness.integratedLufs - spec->lufs) > spec->lufsTol)
        more.append({QStringLiteral("warn"), QStringLiteral("loudness"), -1, -1,
                     QStringLiteral("Integrated %1 LUFS; %2 plays around %3 LUFS (±%4)")
                         .arg(r3(loudness.integratedLufs)).arg(spec->title).arg(spec->lufs).arg(spec->lufsTol),
                     QStringLiteral("set_volume on the mix, then measure again")});
    for (const LoudnessGap &g : loudness.gaps) {
        if (!g.where.isEmpty())
            continue; // lead-in and tail silence are normal
        more.append({QStringLiteral("info"), QStringLiteral("audio_dropout"), a + g.start, a + g.end,
                     QStringLiteral("%1 in the mix (%2 LUFS)").arg(g.kind).arg(r3(g.levelLufs)),
                     QStringLiteral("intended pause? otherwise room tone or music under it")});
    }
    report->insert(QStringLiteral("audio"), audio);
    appendFindings(report, more, limit);
}

// ---------------------------------------------------------------------------------------------
// verify_export

QJsonObject exportReport(const MediaInfo &info, qint64 bytes, const LoudnessReport *loudness,
                         const PlatformSpec *spec, double timelineSeconds, double projectFps)
{
    QList<Finding> findings;
    const double duration = usToSeconds(info.durationUs);
    QJsonObject out{{QStringLiteral("path"), info.path},
                    {QStringLiteral("bytes"), static_cast<double>(bytes)},
                    {QStringLiteral("duration"), r3(duration)}};
    if (spec)
        out.insert(QStringLiteral("platform"), spec->id);

    const StreamInfo *video = nullptr;
    const StreamInfo *audio = nullptr;
    for (const StreamInfo &s : info.streams) {
        if (!video && s.type == StreamInfo::Type::Video && !s.attachedPicture)
            video = &s;
        if (!audio && s.type == StreamInfo::Type::Audio)
            audio = &s;
    }
    const bool audioOnly = spec && spec->aspects.isEmpty() && spec->codecs.isEmpty();
    if (video) {
        out.insert(QStringLiteral("video"), QJsonObject{{QStringLiteral("codec"), video->codecName},
                                                       {QStringLiteral("w"), video->width},
                                                       {QStringLiteral("h"), video->height},
                                                       {QStringLiteral("fps"), r3(video->fps)},
                                                       {QStringLiteral("bit_depth"), video->bitDepth},
                                                       {QStringLiteral("alpha"), video->hasAlpha}});
    } else if (!audioOnly) {
        findings.append({QStringLiteral("fail"), QStringLiteral("no_video"), -1, -1,
                         QStringLiteral("The file has no video stream"), QString()});
    }
    if (audio) {
        QJsonObject a{{QStringLiteral("codec"), audio->codecName},
                      {QStringLiteral("rate"), audio->sampleRate},
                      {QStringLiteral("channels"), audio->channels}};
        if (loudness && loudness->ok) {
            if (loudness->hasIntegrated)
                a.insert(QStringLiteral("lufs"), r3(loudness->integratedLufs));
            if (loudness->hasTruePeak)
                a.insert(QStringLiteral("true_peak_db"), r3(loudness->truePeakDb));
            if (loudness->hasLra)
                a.insert(QStringLiteral("lra"), r3(loudness->lraLu));
            a.insert(QStringLiteral("clipped_samples"), static_cast<double>(loudness->clippedSamples));
        }
        out.insert(QStringLiteral("audio"), a);
    } else {
        findings.append({audioOnly ? QStringLiteral("fail") : QStringLiteral("warn"), QStringLiteral("no_audio"), -1, -1,
                         QStringLiteral("The file has no audio stream"), QString()});
    }

    if (timelineSeconds > 0 && std::abs(duration - timelineSeconds) > 0.1)
        findings.append({QStringLiteral("info"), QStringLiteral("duration"), -1, -1,
                         QStringLiteral("File lasts %1 s, the open timeline %2 s (a work-area export or another project?)")
                             .arg(r3(duration)).arg(r3(timelineSeconds)),
                         QString()});
    if (video && projectFps > 0 && video->fps > 0 && std::abs(video->fps - projectFps) > 0.05)
        findings.append({QStringLiteral("warn"), QStringLiteral("frame_rate"), -1, -1,
                         QStringLiteral("File runs at %1 fps, the project at %2 fps").arg(r3(video->fps)).arg(r3(projectFps)),
                         QStringLiteral("export at the project rate unless the platform needs another")});

    if (spec) {
        if (video && !spec->aspects.isEmpty()) {
            bool aspectOk = false;
            for (const QString &asp : spec->aspects)
                aspectOk = aspectOk || reduceAspectDistance(video->width, video->height, asp) <= 0.01;
            if (!aspectOk)
                findings.append({QStringLiteral("fail"), QStringLiteral("aspect"), -1, -1,
                                 QStringLiteral("%1x%2 is not %3 (%4)").arg(video->width).arg(video->height)
                                     .arg(spec->aspects.join(QStringLiteral(", ")), spec->title),
                                 QStringLiteral("change the project canvas or export size")});
        }
        if (video && spec->minHeight > 0 && qMin(video->width, video->height) < spec->minHeight)
            findings.append({QStringLiteral("warn"), QStringLiteral("resolution"), -1, -1,
                             QStringLiteral("Short side %1 px is under %2 px for %3").arg(qMin(video->width, video->height)).arg(spec->minHeight).arg(spec->title),
                             QStringLiteral("export at the full size")});
        if (video && spec->fpsMax > 0 && video->fps > spec->fpsMax + 0.01)
            findings.append({QStringLiteral("fail"), QStringLiteral("fps_max"), -1, -1,
                             QStringLiteral("%1 fps is above %2's %3 fps").arg(r3(video->fps)).arg(spec->title).arg(spec->fpsMax),
                             QString()});
        if (video && !spec->codecs.isEmpty() && !spec->codecs.contains(video->codecName))
            findings.append({QStringLiteral("fail"), QStringLiteral("codec"), -1, -1,
                             QStringLiteral("Video codec %1 is not one %2 takes (%3)").arg(video->codecName, spec->title,
                                                                                         spec->codecs.join(QStringLiteral(", "))),
                             QStringLiteral("export H.264 (list_export_presets)")});
        if (video && spec->sdrOnly && video->bitDepth > 8)
            findings.append({QStringLiteral("warn"), QStringLiteral("bit_depth"), -1, -1,
                             QStringLiteral("%1-bit video: %2 expects 8-bit SDR, and phones commonly reject other formats")
                                 .arg(video->bitDepth).arg(spec->title),
                             QStringLiteral("export 8-bit 4:2:0")});
        if (video && video->hasAlpha)
            findings.append({QStringLiteral("warn"), QStringLiteral("alpha"), -1, -1,
                             QStringLiteral("The video carries an alpha channel; platforms flatten or reject it"), QString()});
        if (spec->maxDuration > 0 && duration > spec->maxDuration)
            findings.append({QStringLiteral("warn"), QStringLiteral("max_duration"), -1, -1,
                             QStringLiteral("%1 s is over %2 s, %3's limit in the table as of 2026-10-30 (guidance: limits change)")
                                 .arg(r3(duration)).arg(spec->maxDuration).arg(spec->title),
                             QString()});
        if (spec->maxBytes > 0 && bytes > spec->maxBytes)
            findings.append({QStringLiteral("warn"), QStringLiteral("max_bytes"), -1, -1,
                             QStringLiteral("File is over %1's upload size in the table (guidance)").arg(spec->title), QString()});
    }
    if (audio && loudness && loudness->ok) {
        const double ceiling = spec ? spec->truePeak : -1.0;
        if (loudness->hasTruePeak && loudness->truePeakDb > ceiling + 0.1)
            findings.append({QStringLiteral("fail"), QStringLiteral("true_peak"), -1, -1,
                             QStringLiteral("True peak %1 dBTP is above %2 dBTP").arg(r3(loudness->truePeakDb)).arg(ceiling),
                             QStringLiteral("lower the mix or limit it, then export again")});
        if (spec && spec->lufs != 0 && loudness->hasIntegrated
            && std::abs(loudness->integratedLufs - spec->lufs) > spec->lufsTol)
            findings.append({QStringLiteral("warn"), QStringLiteral("loudness"), -1, -1,
                             QStringLiteral("Integrated %1 LUFS; %2 targets %3 LUFS (±%4)").arg(r3(loudness->integratedLufs))
                                 .arg(spec->title).arg(spec->lufs).arg(spec->lufsTol),
                             QStringLiteral("set_volume on the mix, export again")});
        if (loudness->clippedSamples > 0)
            findings.append({QStringLiteral("warn"), QStringLiteral("clipping"), -1, -1,
                             QStringLiteral("%1 samples at full scale").arg(loudness->clippedSamples), QString()});
        if (!loudness->hasTruePeak)
            findings.append({QStringLiteral("warn"), QStringLiteral("silent"), -1, -1,
                             QStringLiteral("The audio track is silent"), QString()});
    } else if (audio && !loudness) {
        out.insert(QStringLiteral("audio_measured"), false);
    }
    out.insert(QStringLiteral("basis"),
               spec ? QStringLiteral("%1 row of ffmpeg-skill's platform table (MIT, as of 2026-10-30); length and size limits are guidance")
                          .arg(spec->title)
                    : QStringLiteral("no platform: measurements and the -1 dBTP ceiling only"));
    writeFindings(&out, findings, 60);
    return ok(out);
}

// ---------------------------------------------------------------------------------------------
// history_diff

namespace {

QJsonValue readable(const QString &key, const QJsonValue &v, QString *outKey)
{
    // Microsecond fields read as seconds under their plain name.
    if (key.endsWith(QLatin1String("Us")) && v.isDouble()) {
        *outKey = key.left(key.size() - 2);
        return r3(v.toDouble() / 1e6);
    }
    *outKey = key;
    return v;
}

QJsonValue summarise(const QJsonValue &v)
{
    if (v.isArray())
        return QStringLiteral("[%1 items]").arg(v.toArray().size());
    if (v.isObject())
        return QStringLiteral("{%1 keys}").arg(v.toObject().size());
    if (v.isString() && v.toString().size() > 80)
        return v.toString().left(79) + QChar(0x2026);
    return v;
}

QJsonObject fieldChanges(const QJsonObject &before, const QJsonObject &after, const QSet<QString> &skip)
{
    QJsonObject changes;
    QSet<QString> keys;
    for (auto it = before.begin(); it != before.end(); ++it)
        keys.insert(it.key());
    for (auto it = after.begin(); it != after.end(); ++it)
        keys.insert(it.key());
    QStringList ordered(keys.begin(), keys.end());
    ordered.sort();
    for (const QString &k : std::as_const(ordered)) {
        if (skip.contains(k))
            continue;
        const QJsonValue x = before.value(k), y = after.value(k);
        if (x == y)
            continue;
        QString name;
        const QJsonValue rx = readable(k, x, &name);
        const QJsonValue ry = readable(k, y, &name);
        if (x.isUndefined()) {
            changes.insert(name, QJsonObject{{QStringLiteral("added"), summarise(ry)}});
        } else if (y.isUndefined()) {
            changes.insert(name, QJsonObject{{QStringLiteral("removed"), summarise(rx)}});
        } else if ((x.isArray() || x.isObject()) && (y.isArray() || y.isObject())) {
            changes.insert(name, QJsonObject{{QStringLiteral("changed"), true},
                                             {QStringLiteral("before"), summarise(rx)},
                                             {QStringLiteral("after"), summarise(ry)}});
        } else {
            changes.insert(name, QJsonArray{summarise(rx), summarise(ry)});
        }
    }
    return changes;
}

struct ClipAt
{
    int track = -1;
    QJsonObject json;
};

QHash<QString, ClipAt> clipsById(const QJsonArray &tracks)
{
    QHash<QString, ClipAt> out;
    for (int ti = 0; ti < tracks.size(); ++ti) {
        for (const QJsonValue &v : tracks.at(ti).toObject().value(QStringLiteral("clips")).toArray()) {
            const QJsonObject c = v.toObject();
            out.insert(c.value(QStringLiteral("id")).toString(), {ti, c});
        }
    }
    return out;
}

QJsonObject clipBrief(const QString &id, const ClipAt &c)
{
    QJsonObject o{{QStringLiteral("id"), id},
                  {QStringLiteral("track"), c.track},
                  {QStringLiteral("type"), c.json.value(QStringLiteral("type"))},
                  {QStringLiteral("start"), r3(c.json.value(QStringLiteral("timelineStartUs")).toDouble() / 1e6)},
                  {QStringLiteral("duration"), r3(c.json.value(QStringLiteral("timelineDurationUs")).toDouble() / 1e6)}};
    const QString name = c.json.value(QStringLiteral("name")).toString();
    if (!name.isEmpty())
        o.insert(QStringLiteral("name"), name);
    return o;
}

} // namespace

QJsonObject projectDiff(const Project &from, const Project &to, int limit)
{
    const QJsonObject a = from.toJson(false);
    const QJsonObject b = to.toJson(false);
    const int cap = qBound(1, limit, 500);
    int total = 0;
    auto room = [&]() { return total < cap; };

    // Project settings, without the parts that are lists of their own or change on every save.
    static const QSet<QString> projectSkip = {QStringLiteral("tracks"), QStringLiteral("assets"),
                                              QStringLiteral("binFolders"), QStringLiteral("sequences"),
                                              QStringLiteral("modifiedAt"), QStringLiteral("createdAt"),
                                              QStringLiteral("version"), QStringLiteral("openSequenceTabs")};
    const QJsonObject settings = fieldChanges(a, b, projectSkip);

    // Tracks by id.
    const QJsonArray ta = a.value(QStringLiteral("tracks")).toArray();
    const QJsonArray tb = b.value(QStringLiteral("tracks")).toArray();
    QHash<QString, QPair<int, QJsonObject>> tracksA, tracksB;
    for (int i = 0; i < ta.size(); ++i)
        tracksA.insert(ta.at(i).toObject().value(QStringLiteral("id")).toString(), {i, ta.at(i).toObject()});
    for (int i = 0; i < tb.size(); ++i)
        tracksB.insert(tb.at(i).toObject().value(QStringLiteral("id")).toString(), {i, tb.at(i).toObject()});
    QJsonArray tracksAdded, tracksRemoved, tracksChanged;
    static const QSet<QString> trackSkip = {QStringLiteral("clips"), QStringLiteral("transitions"), QStringLiteral("id")};
    for (int i = 0; i < tb.size(); ++i) {
        const QJsonObject t = tb.at(i).toObject();
        const QString id = t.value(QStringLiteral("id")).toString();
        if (!tracksA.contains(id)) {
            tracksAdded.append(QJsonObject{{QStringLiteral("index"), i}, {QStringLiteral("type"), t.value(QStringLiteral("type"))}});
            ++total;
            continue;
        }
        const auto &old = tracksA.value(id);
        QJsonObject ch = fieldChanges(old.second, t, trackSkip);
        if (old.first != i)
            ch.insert(QStringLiteral("index"), QJsonArray{old.first, i});
        const QJsonArray trA = old.second.value(QStringLiteral("transitions")).toArray();
        const QJsonArray trB = t.value(QStringLiteral("transitions")).toArray();
        if (trA != trB)
            ch.insert(QStringLiteral("transitions"), QJsonArray{static_cast<int>(trA.size()), static_cast<int>(trB.size())});
        if (!ch.isEmpty() && room()) {
            tracksChanged.append(QJsonObject{{QStringLiteral("index"), i}, {QStringLiteral("fields"), ch}});
            ++total;
        }
    }
    for (int i = 0; i < ta.size(); ++i) {
        const QJsonObject t = ta.at(i).toObject();
        if (!tracksB.contains(t.value(QStringLiteral("id")).toString())) {
            tracksRemoved.append(QJsonObject{{QStringLiteral("index"), i}, {QStringLiteral("type"), t.value(QStringLiteral("type"))}});
            ++total;
        }
    }

    // Clips by id.
    const QHash<QString, ClipAt> ca = clipsById(ta);
    const QHash<QString, ClipAt> cb = clipsById(tb);
    QJsonArray added, removed, changed;
    int addedN = 0, removedN = 0, changedN = 0;
    static const QSet<QString> clipSkip = {QStringLiteral("id")};
    QStringList idsB = cb.keys();
    idsB.sort();
    for (const QString &id : std::as_const(idsB)) {
        const ClipAt &now = cb.value(id);
        if (!ca.contains(id)) {
            ++addedN;
            if (room()) {
                added.append(clipBrief(id, now));
                ++total;
            }
            continue;
        }
        const ClipAt &was = ca.value(id);
        QJsonObject ch = fieldChanges(was.json, now.json, clipSkip);
        if (was.track != now.track)
            ch.insert(QStringLiteral("track"), QJsonArray{was.track, now.track});
        if (ch.isEmpty())
            continue;
        ++changedN;
        if (room()) {
            QJsonObject row = clipBrief(id, now);
            row.insert(QStringLiteral("fields"), ch);
            changed.append(row);
            ++total;
        }
    }
    QStringList idsA = ca.keys();
    idsA.sort();
    for (const QString &id : std::as_const(idsA)) {
        if (cb.contains(id))
            continue;
        ++removedN;
        if (room()) {
            removed.append(clipBrief(id, ca.value(id)));
            ++total;
        }
    }

    QJsonObject out{{QStringLiteral("clips"), QJsonObject{{QStringLiteral("added"), added},
                                                          {QStringLiteral("removed"), removed},
                                                          {QStringLiteral("changed"), changed},
                                                          {QStringLiteral("n_added"), addedN},
                                                          {QStringLiteral("n_removed"), removedN},
                                                          {QStringLiteral("n_changed"), changedN}}},
                    {QStringLiteral("tracks"), QJsonObject{{QStringLiteral("added"), tracksAdded},
                                                           {QStringLiteral("removed"), tracksRemoved},
                                                           {QStringLiteral("changed"), tracksChanged}}},
                    {QStringLiteral("project"), settings},
                    {QStringLiteral("same"), addedN + removedN + changedN == 0 && tracksAdded.isEmpty()
                                                 && tracksRemoved.isEmpty() && tracksChanged.isEmpty() && settings.isEmpty()}};
    const int assetsA = a.value(QStringLiteral("assets")).toArray().size();
    const int assetsB = b.value(QStringLiteral("assets")).toArray().size();
    if (assetsA != assetsB)
        out.insert(QStringLiteral("assets"), QJsonArray{assetsA, assetsB});
    if (addedN + removedN + changedN > added.size() + removed.size() + changed.size())
        out.insert(QStringLiteral("truncated"), true);
    return out;
}

// ---------------------------------------------------------------------------------------------
// apply $ref

namespace {

bool isRefObject(const QJsonObject &o)
{
    return o.size() == 1 && o.contains(QStringLiteral("$ref")) && o.value(QStringLiteral("$ref")).isString();
}

QJsonValue lookup(const QString &ref, const QJsonArray &results, int current, QString *error)
{
    const QStringList parts = ref.split(QLatin1Char('.'), Qt::KeepEmptyParts);
    bool okIndex = false;
    const int n = parts.value(0).toInt(&okIndex);
    if (!okIndex || n < 0) {
        *error = QStringLiteral("$ref \"%1\" must start with the index of an earlier op").arg(ref);
        return {};
    }
    if (n >= current) {
        *error = QStringLiteral("$ref \"%1\" points at op %2, which has not run yet (this is op %3)").arg(ref).arg(n).arg(current);
        return {};
    }
    if (n >= results.size()) {
        *error = QStringLiteral("$ref \"%1\": op %2 has no result").arg(ref).arg(n);
        return {};
    }
    QJsonValue v = results.at(n).toObject().value(QStringLiteral("result"));
    for (int i = 1; i < parts.size(); ++i) {
        const QString &p = parts.at(i);
        bool isIndex = false;
        const int idx = p.toInt(&isIndex);
        if (v.isArray() && isIndex) {
            const QJsonArray arr = v.toArray();
            if (idx < 0 || idx >= arr.size()) {
                *error = QStringLiteral("$ref \"%1\": index %2 is out of range (%3 items)").arg(ref).arg(idx).arg(arr.size());
                return {};
            }
            v = arr.at(idx);
        } else if (v.isObject() && v.toObject().contains(p)) {
            v = v.toObject().value(p);
        } else {
            QStringList have;
            if (v.isObject())
                have = v.toObject().keys();
            *error = QStringLiteral("$ref \"%1\": no \"%2\" in op %3's result%4")
                         .arg(ref, p).arg(n)
                         .arg(have.isEmpty() ? QString() : QStringLiteral(" (keys: %1)").arg(have.join(QStringLiteral(", "))));
            return {};
        }
    }
    return v;
}

} // namespace

bool containsBatchRef(const QJsonValue &value)
{
    if (value.isObject()) {
        const QJsonObject o = value.toObject();
        if (isRefObject(o))
            return true;
        for (auto it = o.begin(); it != o.end(); ++it)
            if (containsBatchRef(it.value()))
                return true;
    } else if (value.isArray()) {
        for (const QJsonValue &v : value.toArray())
            if (containsBatchRef(v))
                return true;
    }
    return false;
}

QJsonValue resolveBatchRefs(const QJsonValue &value, const QJsonArray &results, int current, QString *error)
{
    if (!error->isEmpty())
        return {};
    if (value.isObject()) {
        const QJsonObject o = value.toObject();
        if (isRefObject(o))
            return lookup(o.value(QStringLiteral("$ref")).toString(), results, current, error);
        QJsonObject copy;
        for (auto it = o.begin(); it != o.end(); ++it) {
            copy.insert(it.key(), resolveBatchRefs(it.value(), results, current, error));
            if (!error->isEmpty())
                return {};
        }
        return copy;
    }
    if (value.isArray()) {
        QJsonArray copy;
        for (const QJsonValue &v : value.toArray()) {
            copy.append(resolveBatchRefs(v, results, current, error));
            if (!error->isEmpty())
                return {};
        }
        return copy;
    }
    return value;
}

} // namespace drift::mcp
