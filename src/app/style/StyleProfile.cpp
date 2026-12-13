#include "app/style/StyleProfile.h"

#include "core/project/Project.h"

#include <QDateTime>
#include <QJsonArray>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace dafin::style {
namespace {

constexpr int kMaxActions = 60;

double secondsOf(drift::TimeUs us)
{
    return static_cast<double>(us) / 1000000.0;
}

double percentile(const std::vector<double> &sorted, double p)
{
    if (sorted.empty())
        return 0.0;
    const double pos = p * static_cast<double>(sorted.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(pos));
    const size_t hi = std::min(sorted.size() - 1, lo + 1);
    return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - static_cast<double>(lo));
}

double round2(double v)
{
    return std::round(v * 100.0) / 100.0;
}

// (na * a + nb * b) / (na + nb) for every number key; a key only one side has is kept as it is.
QJsonObject weightedMean(const QJsonObject &a, int na, const QJsonObject &b, int nb)
{
    QJsonObject out = a;
    for (auto it = b.begin(); it != b.end(); ++it) {
        if (!it.value().isDouble())
            continue;
        const QString key = it.key();
        if (a.value(key).isDouble() && na > 0 && nb > 0) {
            const double v = (a.value(key).toDouble() * na + it.value().toDouble() * nb) / (na + nb);
            out.insert(key, round2(v));
        } else if (!(a.value(key).isDouble() && na > 0)) {
            out.insert(key, it.value());
        }
    }
    return out;
}

QJsonObject addCounts(const QJsonObject &a, const QJsonObject &b)
{
    QJsonObject sum = a;
    for (auto it = b.begin(); it != b.end(); ++it)
        sum.insert(it.key(), sum.value(it.key()).toInt(0) + it.value().toInt(0));
    std::vector<std::pair<QString, int>> rows;
    for (auto it = sum.begin(); it != sum.end(); ++it)
        rows.emplace_back(it.key(), it.value().toInt());
    std::sort(rows.begin(), rows.end(), [](const auto &x, const auto &y) {
        return x.second != y.second ? x.second > y.second : x.first < y.first;
    });
    QJsonObject out;
    for (size_t i = 0; i < rows.size() && i < static_cast<size_t>(kMaxActions); ++i)
        out.insert(rows[i].first, rows[i].second);
    return out;
}

QString num(double v)
{
    return QString::number(v, 'f', 1);
}

} // namespace

QString sanitizeCategory(const QString &raw)
{
    QString out;
    bool dash = false;
    for (const QChar c : raw.trimmed().toLower()) {
        if (c.isLetterOrNumber()) {
            out.append(c);
            dash = false;
        } else if (!out.isEmpty() && !dash) {
            out.append(QLatin1Char('-'));
            dash = true;
        }
    }
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    out = out.left(40);
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    return out.isEmpty() ? QStringLiteral("general") : out;
}

QStringList orderStyles(const QStringList &styles, const QStringList &order)
{
    QStringList out;
    for (const QString &s : order)
        if (styles.contains(s) && !out.contains(s))
            out << s;
    for (const QString &s : styles)
        if (!out.contains(s))
            out << s;
    return out;
}

QString normalizeActionLabel(const QString &undoText)
{
    QString s = undoText;
    // Quoted names: 'beach.mp4', "Title 1", “x”.
    static const QRegularExpression quoted(QStringLiteral("(['\"\\x{2018}\\x{201C}\\x{00AB}])[^'\"\\x{2019}\\x{201D}\\x{00BB}]*(['\"\\x{2019}\\x{201D}\\x{00BB}])"));
    s.replace(quoted, QStringLiteral("…"));
    QStringList words;
    for (const QString &w : s.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)) {
        if (w.contains(QLatin1Char('/')) || w.contains(QLatin1Char('\\')) || w.contains(QLatin1Char(':'))
            || w.contains(QLatin1Char('@')))
            words << QStringLiteral("…");
        else
            words << w;
    }
    s = words.join(QLatin1Char(' ')).toLower();
    static const QRegularExpression digits(QStringLiteral("[0-9]+([.,][0-9]+)?"));
    s.replace(digits, QStringLiteral("#"));
    s = s.simplified().left(60).trimmed();
    return s.isEmpty() ? QStringLiteral("edit") : s;
}

QJsonObject analyzeProject(const drift::Project &project)
{
    std::vector<double> shots;
    drift::TimeUs endUs = 0;
    int transitions = 0, textClips = 0, subtitleClips = 0, fadeClips = 0, allClips = 0;
    int effectCount = 0, reversed = 0, speedChanged = 0, audioTracks = 0, videoLayers = 0, duckedClips = 0;

    for (const drift::Track &track : project.tracks()) {
        if (track.clips.isEmpty())
            continue;
        transitions += track.transitions.size();
        if (track.type == drift::TrackType::Audio)
            ++audioTracks;
        if (track.type == drift::TrackType::Video)
            ++videoLayers;
        for (const drift::Clip &clip : track.clips) {
            ++allClips;
            endUs = std::max(endUs, clip.timelineStart + clip.timelineDuration);
            if (clip.fadeInUs > 0 || clip.fadeOutUs > 0)
                ++fadeClips;
            if (!clip.duckWindows.isEmpty())
                ++duckedClips;
            if (clip.type == drift::ClipType::Text)
                ++textClips;
            else if (clip.type == drift::ClipType::Subtitle)
                ++subtitleClips;
            if (track.type == drift::TrackType::Video
                && (clip.type == drift::ClipType::Video || clip.type == drift::ClipType::Image
                    || clip.type == drift::ClipType::Composite)) {
                shots.push_back(secondsOf(clip.timelineDuration));
                effectCount += clip.effects.size();
                if (clip.reverse)
                    ++reversed;
                if (std::abs(clip.effectiveSpeed() - 1.0) > 0.001)
                    ++speedChanged;
            }
        }
    }

    QJsonObject out;
    const int n = static_cast<int>(shots.size());
    out.insert(QStringLiteral("shotCount"), n);
    if (n == 0)
        return out;
    std::sort(shots.begin(), shots.end());
    double sum = 0;
    for (double s : shots)
        sum += s;
    const double minutes = std::max(secondsOf(endUs) / 60.0, 1.0 / 60.0);
    out.insert(QStringLiteral("lengthMinutes"), round2(minutes));
    out.insert(QStringLiteral("avgShotSec"), round2(sum / n));
    out.insert(QStringLiteral("medianShotSec"), round2(percentile(shots, 0.5)));
    out.insert(QStringLiteral("p10ShotSec"), round2(percentile(shots, 0.1)));
    out.insert(QStringLiteral("p90ShotSec"), round2(percentile(shots, 0.9)));
    out.insert(QStringLiteral("cutsPerMinute"), round2(n / minutes));
    out.insert(QStringLiteral("transitionsPerMinute"), round2(transitions / minutes));
    out.insert(QStringLiteral("textClipsPerMinute"), round2((textClips + subtitleClips) / minutes));
    out.insert(QStringLiteral("effectsPerShot"), round2(static_cast<double>(effectCount) / n));
    out.insert(QStringLiteral("reversedShare"), round2(static_cast<double>(reversed) / n));
    out.insert(QStringLiteral("speedChangedShare"), round2(static_cast<double>(speedChanged) / n));
    out.insert(QStringLiteral("fadeShare"), round2(allClips > 0 ? static_cast<double>(fadeClips) / allClips : 0.0));
    out.insert(QStringLiteral("audioTracksUsed"), audioTracks);
    out.insert(QStringLiteral("videoLayersUsed"), videoLayers);
    out.insert(QStringLiteral("duckedClips"), duckedClips);
    return out;
}

QJsonObject newProfile(const QString &category)
{
    return {{QStringLiteral("format"), QStringLiteral("dafin-style-profile")},
            {QStringLiteral("version"), kFormatVersion},
            {QStringLiteral("category"), sanitizeCategory(category)},
            {QStringLiteral("sessions"), 0},
            {QStringLiteral("minutes"), 0.0},
            {QStringLiteral("timelineSessions"), 0},
            {QStringLiteral("timeline"), QJsonObject()},
            {QStringLiteral("behaviourSessions"), 0},
            {QStringLiteral("behaviour"), QJsonObject()},
            {QStringLiteral("actions"), QJsonObject()},
            {QStringLiteral("markers"), 0},
            {QStringLiteral("updatedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
}

QJsonObject mergeSession(const QJsonObject &profileIn, const QJsonObject &session)
{
    QJsonObject p = profileIn.isEmpty() ? newProfile(session.value(QStringLiteral("category")).toString()) : profileIn;
    p.insert(QStringLiteral("sessions"), p.value(QStringLiteral("sessions")).toInt() + 1);
    const double minutes = session.value(QStringLiteral("minutes")).toDouble();
    p.insert(QStringLiteral("minutes"), round2(p.value(QStringLiteral("minutes")).toDouble() + minutes));

    const QJsonObject tl = session.value(QStringLiteral("timeline")).toObject();
    if (tl.value(QStringLiteral("shotCount")).toInt() > 0) {
        const int n = p.value(QStringLiteral("timelineSessions")).toInt();
        p.insert(QStringLiteral("timeline"),
                 weightedMean(p.value(QStringLiteral("timeline")).toObject(), n, tl, 1));
        p.insert(QStringLiteral("timelineSessions"), n + 1);
    }
    if (minutes > 0.0) {
        const int edits = session.value(QStringLiteral("edits")).toInt();
        const int undos = session.value(QStringLiteral("undos")).toInt();
        const QJsonObject b{{QStringLiteral("editsPerMinute"), round2(edits / minutes)},
                            {QStringLiteral("undoShare"), round2(edits + undos > 0 ? static_cast<double>(undos) / (edits + undos) : 0.0)}};
        const int n = p.value(QStringLiteral("behaviourSessions")).toInt();
        p.insert(QStringLiteral("behaviour"), weightedMean(p.value(QStringLiteral("behaviour")).toObject(), n, b, 1));
        p.insert(QStringLiteral("behaviourSessions"), n + 1);
    }
    p.insert(QStringLiteral("actions"),
             addCounts(p.value(QStringLiteral("actions")).toObject(), session.value(QStringLiteral("actions")).toObject()));
    p.insert(QStringLiteral("markers"),
             p.value(QStringLiteral("markers")).toInt() + session.value(QStringLiteral("markers")).toArray().size());
    p.insert(QStringLiteral("updatedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    return p;
}

QJsonObject mergeProfiles(const QJsonObject &a, const QJsonObject &b)
{
    if (a.isEmpty())
        return b;
    if (b.isEmpty())
        return a;
    QJsonObject p = a;
    p.insert(QStringLiteral("sessions"), a.value(QStringLiteral("sessions")).toInt() + b.value(QStringLiteral("sessions")).toInt());
    p.insert(QStringLiteral("minutes"), round2(a.value(QStringLiteral("minutes")).toDouble() + b.value(QStringLiteral("minutes")).toDouble()));
    const int ta = a.value(QStringLiteral("timelineSessions")).toInt();
    const int tb = b.value(QStringLiteral("timelineSessions")).toInt();
    p.insert(QStringLiteral("timeline"), weightedMean(a.value(QStringLiteral("timeline")).toObject(), ta,
                                                      b.value(QStringLiteral("timeline")).toObject(), tb));
    p.insert(QStringLiteral("timelineSessions"), ta + tb);
    const int ba = a.value(QStringLiteral("behaviourSessions")).toInt();
    const int bb = b.value(QStringLiteral("behaviourSessions")).toInt();
    p.insert(QStringLiteral("behaviour"), weightedMean(a.value(QStringLiteral("behaviour")).toObject(), ba,
                                                       b.value(QStringLiteral("behaviour")).toObject(), bb));
    p.insert(QStringLiteral("behaviourSessions"), ba + bb);
    p.insert(QStringLiteral("actions"), addCounts(a.value(QStringLiteral("actions")).toObject(), b.value(QStringLiteral("actions")).toObject()));
    p.insert(QStringLiteral("markers"), a.value(QStringLiteral("markers")).toInt() + b.value(QStringLiteral("markers")).toInt());
    p.insert(QStringLiteral("updatedAt"), std::max(a.value(QStringLiteral("updatedAt")).toString(), b.value(QStringLiteral("updatedAt")).toString()));
    return p;
}

QString toMarkdown(const QJsonObject &p)
{
    const QString cat = p.value(QStringLiteral("category")).toString();
    const QJsonObject tl = p.value(QStringLiteral("timeline")).toObject();
    const QJsonObject bh = p.value(QStringLiteral("behaviour")).toObject();
    QString s;
    s += QStringLiteral("# Editing style: %1\n\n").arg(cat);
    s += QStringLiteral("Learned by Dafin from %1 session(s), %2 minutes of editing, in the \"%3\" category only. "
                        "Treat it as the editor's habits for this kind of video, not as rules.\n\n")
             .arg(p.value(QStringLiteral("sessions")).toInt())
             .arg(num(p.value(QStringLiteral("minutes")).toDouble()), cat);
    if (!tl.isEmpty()) {
        s += QStringLiteral("## Pacing and structure (average over %1 finished timeline(s))\n").arg(p.value(QStringLiteral("timelineSessions")).toInt());
        auto line = [&](const char *key, const QString &label, const QString &unit = {}) {
            if (tl.contains(QLatin1String(key)))
                s += QStringLiteral("- %1: %2%3\n").arg(label, num(tl.value(QLatin1String(key)).toDouble()), unit);
        };
        line("avgShotSec", QStringLiteral("average shot length"), QStringLiteral(" s"));
        line("medianShotSec", QStringLiteral("median shot length"), QStringLiteral(" s"));
        line("p10ShotSec", QStringLiteral("shortest 10% of shots are under"), QStringLiteral(" s"));
        line("p90ShotSec", QStringLiteral("longest 10% of shots are over"), QStringLiteral(" s"));
        line("cutsPerMinute", QStringLiteral("cuts per minute"));
        line("transitionsPerMinute", QStringLiteral("transitions per minute"));
        line("textClipsPerMinute", QStringLiteral("titles and subtitles per minute"));
        line("effectsPerShot", QStringLiteral("effects per shot"));
        line("reversedShare", QStringLiteral("share of shots reversed (0-1)"));
        line("speedChangedShare", QStringLiteral("share of shots with changed speed (0-1)"));
        line("fadeShare", QStringLiteral("share of clips with a fade (0-1)"));
        line("audioTracksUsed", QStringLiteral("audio tracks used"));
        line("videoLayersUsed", QStringLiteral("video layers used"));
        s += QLatin1Char('\n');
    }
    if (!bh.isEmpty()) {
        s += QStringLiteral("## Working habits\n");
        s += QStringLiteral("- edits per minute: %1\n").arg(num(bh.value(QStringLiteral("editsPerMinute")).toDouble()));
        s += QStringLiteral("- share of steps that were undone (0-1): %1\n\n").arg(num(bh.value(QStringLiteral("undoShare")).toDouble()));
    }
    const QJsonObject actions = p.value(QStringLiteral("actions")).toObject();
    if (!actions.isEmpty()) {
        s += QStringLiteral("## Most used actions (count)\n");
        std::vector<std::pair<QString, int>> rows;
        for (auto it = actions.begin(); it != actions.end(); ++it)
            rows.emplace_back(it.key(), it.value().toInt());
        std::sort(rows.begin(), rows.end(), [](const auto &x, const auto &y) {
            return x.second != y.second ? x.second > y.second : x.first < y.first;
        });
        for (size_t i = 0; i < rows.size() && i < 20; ++i)
            s += QStringLiteral("- %1: %2\n").arg(rows[i].first).arg(rows[i].second);
        s += QLatin1Char('\n');
    }
    const int markers = p.value(QStringLiteral("markers")).toInt();
    if (markers > 0)
        s += QStringLiteral("The editor flagged %1 moment(s) as \"good\" while learning.\n\n").arg(markers);
    s += QStringLiteral("Updated: %1\n").arg(p.value(QStringLiteral("updatedAt")).toString());
    return s;
}

} // namespace dafin::style
