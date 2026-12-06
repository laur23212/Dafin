#pragma once

// Dafin: read-only reviews of an edit for agents (edit_report, verify_export, history_diff) and
// the $ref resolver of apply. Everything here is a pure function of its inputs (a project, a probe
// result, a loudness report), so it is tested without an editor; McpDispatcher gathers the inputs.

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

struct MediaInfo;

namespace drift {
class Project;
struct LoudnessReport;
} // namespace drift

namespace drift::mcp {

// A delivery destination: the frame and loudness a file is held to, and the part of a vertical
// frame the app's own buttons and captions cover. Values from ffmpeg-skill's platform table
// (kajisho5, MIT, as of 2026-10-30); upload limits are guidance, platforms change them.
struct PlatformSpec
{
    QString id;
    QString title;
    QStringList aspects;     // "9:16", ...; empty = any
    int minHeight = 0;
    double fpsMax = 0;       // 0 = no limit
    QStringList codecs;      // FFmpeg codec names; empty = any
    double maxDuration = 0;  // seconds, 0 = none (guidance)
    double maxBytes = 0;     // 0 = none (guidance)
    double lufs = 0;         // integrated target
    double lufsTol = 0;
    double truePeak = -1.0;  // dBTP ceiling
    bool sdrOnly = false;
    // Fractions of the frame each edge's UI covers.
    double safeTop = 0, safeBottom = 0, safeLeft = 0, safeRight = 0;
};

const PlatformSpec *platformSpec(const QString &id);
QStringList platformIds();

struct EditReportOptions
{
    double start = 0.0;   // timeline seconds
    double end = -1.0;    // < 0 = timeline end
    QString platform;     // optional, adds the caption safe-area check
    int limit = 60;       // findings kept
};

// Cuts, shot lengths, flash frames, empty stretches, inserts and how much of the bottom picture
// track stays visible, hard audio cuts, caption reading speed and line length. Timeline only:
// the mixed loudness is measured by the caller and merged with mergeLoudnessFindings().
QJsonObject editReport(const Project &project, const EditReportOptions &options);

// Adds {audio:{...}} and the loudness findings of a measured span to a report built above (with a
// limit high enough to keep every finding), then keeps the first `limit` findings.
void mergeLoudnessFindings(QJsonObject *report, const LoudnessReport &loudness, const PlatformSpec *spec, int limit);
// Keeps the first `limit` findings of a report built with a higher limit.
void limitFindings(QJsonObject *report, int limit);

// Two audible clips meeting on a track with no fade, no transition and no continuous source:
// where a cut can click. `prev`/`next` are clip ids, `at` the timeline second they meet.
struct HardAudioCut
{
    int track = -1;
    QString prev;
    QString next;
    double at = 0.0;
};
QList<HardAudioCut> findHardAudioCuts(const Project &project, double start, double end);

// A rendered file against a destination. `loudness` may be null (no audio stream, or not
// measured). timelineSeconds/projectFps describe the open project, 0 when not known.
QJsonObject exportReport(const MediaInfo &info, qint64 bytes, const LoudnessReport *loudness,
                         const PlatformSpec *spec, double timelineSeconds, double projectFps);

// What changed between two project states: tracks, clips (by id) and project settings.
QJsonObject projectDiff(const Project &from, const Project &to, int limit);

// apply's back references: every {"$ref":"N.path.to.value"} inside `value` is replaced by that
// value from the result of op N (N < current). Sets *error and returns {} when one cannot be
// resolved.
QJsonValue resolveBatchRefs(const QJsonValue &value, const QJsonArray &results, int current, QString *error);
bool containsBatchRef(const QJsonValue &value);

} // namespace drift::mcp
