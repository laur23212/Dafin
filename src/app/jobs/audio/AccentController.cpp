#include "app/jobs/audio/AccentController.h"

#include "app/editor/AppController.h"
#include "app/editor/appcontroller/AppControllerInternal.h"
#include "app/jobs/JobRegistry.h"
#include "app/online/addons/DirectAddons.h"
#include "core/base/LowSpec.h"
#include "core/base/SafeMode.h"
#include "core/edit/TimelineOps.h"
#include "engine/decode/readers/ClipReaderPool.h"
#include "engine/encode/writers/AudioFileWriter.h"
#include "engine/ml/speech/SpeechAudio.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>
#include <memory>

using namespace dafin::accent;

namespace {

constexpr quint64 kAccentScanStreamId = 0xA5'11'5C'A4'00'00'00'41ull;
constexpr char kLastAccentKey[] = "accent/last";
constexpr char kIntonationKey[] = "accent/intonation";
constexpr char kTrackPrefix[] = "track:";
// A card with less than this gets the processor build of the engine, as AI music does.
constexpr double kGraphicsBuildGb = 4.0;

bool carriesSound(const drift::Clip &clip)
{
    return (clip.type == drift::ClipType::Audio
            || (clip.type == drift::ClipType::Video && !clip.suppressEmbeddedAudio))
           && !clip.path.isEmpty() && clip.sequenceId.isEmpty() && clip.srcOut > clip.srcIn;
}

// The clip whose sound `clip` plays: itself, or the audio partner of a video whose sound was
// separated (the rule of the vocal remover and Audio tools).
const drift::Clip *heardClip(const drift::Project &project, const drift::Clip &clip)
{
    if (carriesSound(clip))
        return &clip;
    for (const drift::ClipRef &ref : drift::linkedPartners(project, clip)) {
        if (project.tracks().at(ref.trackIndex).type != drift::TrackType::Audio)
            continue;
        const drift::Clip &partner = project.tracks().at(ref.trackIndex).clips.at(ref.clipIndex);
        if (carriesSound(partner))
            return &partner;
    }
    return nullptr;
}

bool findClip(const drift::Project &project, const QString &id, int *trackOut, int *clipOut)
{
    for (int t = 0; t < project.tracks().size(); ++t) {
        const QList<drift::Clip> &clips = project.tracks().at(t).clips;
        for (int c = 0; c < clips.size(); ++c) {
            if (clips.at(c).id == id) {
                *trackOut = t;
                *clipOut = c;
                return true;
            }
        }
    }
    return false;
}

// What a converted file was made from, written beside it.
struct Origin
{
    QString path;
    int stream = 0;
    drift::TimeUs in = 0;
    QString assetId;
};

QString originFile(const QString &path)
{
    return path + QStringLiteral(".json");
}

bool readOrigin(const QString &path, Origin *out)
{
    if (!path.endsWith(QLatin1String("-accent.flac")))
        return false;
    QFile file(originFile(path));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    out->path = o.value(QStringLiteral("original")).toString();
    out->stream = o.value(QStringLiteral("stream")).toInt();
    out->in = drift::TimeUs(o.value(QStringLiteral("inUs")).toDouble());
    out->assetId = o.value(QStringLiteral("asset")).toString();
    return !out->path.isEmpty() && QFileInfo(out->path).isFile();
}

void writeOrigin(const QString &path, const Origin &origin, const QString &accentId)
{
    QSaveFile file(originFile(path));
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonObject{{QStringLiteral("original"), origin.path},
                                         {QStringLiteral("stream"), origin.stream},
                                         {QStringLiteral("inUs"), double(origin.in)},
                                         {QStringLiteral("asset"), origin.assetId},
                                         {QStringLiteral("accent"), accentId}})
                   .toJson());
    file.commit();
}

// [in, out) of a recording, mono. Empty when cancelled.
std::vector<float> readRecording(const QString &path, int stream, drift::TimeUs in, drift::TimeUs out, int rate,
                                 const std::function<bool()> &cancelled)
{
    const qint64 total = std::max<qint64>(0, (out - in) * rate / drift::kUsPerSecond);
    std::vector<float> pcm(size_t(total), 0.0f);
    std::vector<float> stereo(8192 * 2);
    for (qint64 at = 0; at < total;) {
        if (cancelled())
            return {};
        const int want = int(std::min<qint64>(8192, total - at));
        const int got = ClipReaderPool::instance().readAudioInterleaved(
            path, kAccentScanStreamId, in + drift::TimeUs(at * drift::kUsPerSecond / rate), want, rate,
            stereo.data(), stream);
        // Past the decodable end: the rest stays silent, so the length is kept.
        if (got <= 0)
            break;
        for (int i = 0; i < got; ++i)
            pcm[size_t(at + i)] = 0.5f * (stereo[size_t(i) * 2] + stereo[size_t(i) * 2 + 1]);
        at += got;
    }
    return pcm;
}

QString languageName(const QString &code)
{
    const QLocale locale(code);
    return locale.language() == QLocale::C ? code : QLocale::languageToString(locale.language());
}

} // namespace

QString AccentController::Window::key() const
{
    return QStringLiteral("%1|%2|%3|%4").arg(original).arg(stream).arg(in).arg(out);
}

AccentController::AccentController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
{
    m_targetTimer = new QTimer(this);
    m_targetTimer->setSingleShot(true);
    m_targetTimer->setInterval(0);
    connect(m_targetTimer, &QTimer::timeout, this, &AccentController::refreshTargets);
    const auto later = [this] {
        if (!m_targetTimer->isActive())
            m_targetTimer->start();
    };
    connect(m_app, &AppController::selectionChanged, this, later);
    connect(m_app, &AppController::tracksChanged, this, later);
    connect(m_app, &AppController::projectReset, this, later);
    connect(&m_app->m_undoStack, &QUndoStack::indexChanged, this, later);
}

void AccentController::setHardware(std::function<double()> vramGb, std::function<double()> ramGb)
{
    m_vramGb = std::move(vramGb);
    m_ramGb = std::move(ramGb);
    refresh();
}

void AccentController::setForTesting(const Tools &tools, Transcriber transcriber)
{
    m_testTools = tools;
    m_transcriber = std::move(transcriber);
    m_testing = true;
    refresh();
}

Tools AccentController::tools() const
{
    return m_testing ? m_testTools : installedTools();
}

void AccentController::refresh()
{
    emit accentsChanged();
}

QVariantList AccentController::accents() const
{
    const Tools t = tools();
    const double vram = m_vramGb ? m_vramGb() : 0.0;
    const double ram = m_ramGb ? m_ramGb() : 0.0;
    const bool offered = available();
    QVariantList out;
    for (const Accent &a : dafin::accent::accents()) {
        // Before anything is installed: the build installIds() would choose.
        const bool graphics = a.neutral || (t.exe.isEmpty() ? vram >= kGraphicsBuildGb : t.graphics);
        const Place place = placeFor(a, melodyFor(a), graphics, vram, ram);
        QString where;
        if (!offered)
            where = tr("There is no accent engine for this kind of computer yet.");
        else if (place == Place::TooSmall)
            where = a.neutral ? tr("Needs a graphics card with at least 6 GB of memory. The other accents run on any computer.")
                              : tr("Needs a computer with more memory: 6 GB, or 8 GB for the AI intonation.");
        else if (place == Place::Processor)
            where = tr("Runs on the processor. Expect it to take several times as long as the recording.");
        else
            where = tr("Runs on your graphics card.");
        out.append(QVariantMap{{QStringLiteral("id"), a.id},
                               {QStringLiteral("name"), a.name},
                               {QStringLiteral("hint"), a.hint},
                               {QStringLiteral("neutral"), a.neutral},
                               {QStringLiteral("ready"), isReady(a.id)},
                               {QStringLiteral("fits"), offered && place != Place::TooSmall},
                               {QStringLiteral("where"), where}});
    }
    return out;
}

bool AccentController::isReady(const QString &accentId) const
{
    const Accent *a = accent(accentId);
    if (!a || !ready(*a, melodyFor(*a), tools()))
        return false;
    // A chosen accent has to hear the words first.
    return a->neutral || m_transcriber || drift::WhisperTranscriber::modelPresent();
}

bool AccentController::available() const
{
    // No build of the engine for macOS or ARM.
    return !tools().exe.isEmpty() || drift::addon::direct::find(QStringLiteral("dafin.audiocpp.vulkan"));
}

bool AccentController::anyReady() const
{
    const QList<Accent> &all = dafin::accent::accents();
    return std::any_of(all.begin(), all.end(), [this](const Accent &a) { return isReady(a.id); });
}

QStringList AccentController::installIds(const QString &accentId) const
{
    const Accent *a = accent(accentId);
    if (!a)
        return {};
    const Tools t = tools();
    const double vram = m_vramGb ? m_vramGb() : 0.0;
    QStringList ids;
    if (a->neutral) {
        if (t.exe.isEmpty() || !t.graphics)
            ids << QStringLiteral("dafin.audiocpp.vulkan");
        if (t.editor.isEmpty())
            ids << QStringLiteral("dafin.accent.neutral");
        return ids;
    }
    if (t.exe.isEmpty())
        ids << (vram >= kGraphicsBuildGb ? QStringLiteral("dafin.audiocpp.vulkan") : QStringLiteral("dafin.audiocpp.cpu"));
    if (t.espeakLibrary.isEmpty())
        ids << QStringLiteral("dafin.espeak-ng");
    if (t.reader.isEmpty() || t.matcher.isEmpty())
        ids << QStringLiteral("dafin.accent.voices");
    if (melodyFor(*a) == Melody::Performed && t.performer.isEmpty())
        ids << QStringLiteral("dafin.accent.performer");
    if (!m_transcriber && !drift::WhisperTranscriber::modelPresent())
        ids << QStringLiteral("whisper.small") << QStringLiteral("silero.vad");
    return ids;
}

QString AccentController::lastAccent() const
{
    const QString id = QSettings().value(QLatin1String(kLastAccentKey)).toString();
    return accent(id) ? id : dafin::accent::accents().first().id;
}

void AccentController::setLastAccent(const QString &id)
{
    if (!accent(id) || id == lastAccent())
        return;
    QSettings().setValue(QLatin1String(kLastAccentKey), id);
    emit lastAccentChanged();
}

QString AccentController::intonation() const
{
    const QString id = QSettings().value(QLatin1String(kIntonationKey)).toString();
    return id == QLatin1String("reader") || id == QLatin1String("mine-ai") ? id : QStringLiteral("mine");
}

void AccentController::setIntonation(const QString &id)
{
    if (id == intonation())
        return;
    QSettings().setValue(QLatin1String(kIntonationKey), id);
    // What is ready, what fits and what to download all depend on it.
    emit accentsChanged();
}

Melody AccentController::melodyFor(const Accent &a) const
{
    const QString id = intonation();
    if (id == QLatin1String("reader"))
        return Melody::Reader;
    return id == QLatin1String("mine-ai") && performs(a) ? Melody::Performed : Melody::Own;
}

QVariantList AccentController::intonations(const QString &accentId) const
{
    const Accent *a = accent(accentId);
    if (!a || a->neutral)
        return {};
    const auto row = [](const char *id, const QString &name, const QString &hint, bool nonCommercial) {
        return QVariantMap{{QStringLiteral("id"), QLatin1String(id)},
                           {QStringLiteral("name"), name},
                           {QStringLiteral("hint"), hint},
                           {QStringLiteral("nonCommercial"), nonCommercial}};
    };
    QVariantList out{
        row("mine", tr("Mine"),
            tr("The new accent follows your own pitch and emphasis."), false),
        row("reader", tr("The native speaker's"),
            tr("Sounds the most native; the melody of the sentences is no longer yours."), false),
    };
    if (performs(*a)) {
        out.append(row("mine-ai", tr("Mine, by AI (non-commercial)"),
                       tr("Vevo2 says each phrase again on your melody. An extra 3.2 GB. Its licence forbids "
                          "commercial use, so not for monetised videos."), true));
    }
    return out;
}

// ---- targets ---------------------------------------------------------------------------------

bool AccentController::canImprove(int trackIndex, int clipIndex) const
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex) || m_app->m_project.tracks().at(trackIndex).locked)
        return false;
    const drift::Clip &clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const drift::Clip *heard = heardClip(m_app->m_project, clip);
    if (!heard)
        return false;
    const drift::MediaAsset *asset =
        heard->assetId.isEmpty() ? nullptr : m_app->m_project.asset(heard->assetId);
    return !asset || !asset->hasAudioKnown || asset->hasAudio;
}

QString AccentController::targetForClip(int trackIndex, int clipIndex) const
{
    return m_app->isValidClipIndex(trackIndex, clipIndex)
               ? QStringLiteral("clip:") + m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).id
               : QString();
}

QString AccentController::resolved(const QString &target) const
{
    return target == QLatin1String("clip") ? targetForClip(m_app->m_selectedTrack, m_app->m_selectedClip) : target;
}

QList<AccentController::Source> AccentController::collect(const QString &asked) const
{
    const drift::Project &project = m_app->m_project;
    const QString target = resolved(asked);
    QList<QPair<int, int>> refs;
    if (target.startsWith(QLatin1String("clip:"))) {
        int t = -1, c = -1;
        if (findClip(project, target.mid(5), &t, &c))
            refs.append({t, c});
    } else if (target.startsWith(QLatin1String(kTrackPrefix))) {
        bool ok = false;
        const int t = target.mid(int(qstrlen(kTrackPrefix))).toInt(&ok);
        if (ok && t >= 0 && t < project.tracks().size()) {
            for (int c = 0; c < project.tracks().at(t).clips.size(); ++c)
                refs.append({t, c});
        }
    }
    QList<Source> out;
    for (const auto &[t, c] : std::as_const(refs)) {
        if (!canImprove(t, c))
            continue;
        const drift::Clip &heard = *heardClip(project, project.tracks().at(t).clips.at(c));
        if (std::any_of(out.begin(), out.end(), [&](const Source &s) { return s.clipId == heard.id; }))
            continue;
        Source s;
        s.clipId = heard.id;
        s.path = heard.path;
        s.srcIn = heard.srcIn;
        s.srcOut = heard.srcOut;
        s.original = heard.path;
        s.stream = heard.audioStreamIndex;
        s.in = heard.srcIn;
        s.out = heard.srcOut;
        s.assetId = heard.assetId;
        // A recording that was converted before: start from what it was made of.
        if (Origin origin; readOrigin(heard.path, &origin)) {
            s.original = origin.path;
            s.stream = origin.stream;
            s.in += origin.in;
            s.out += origin.in;
            s.assetId = origin.assetId;
        }
        out.append(s);
    }
    return out;
}

QList<AccentController::Window> AccentController::windowsOf(const QList<Source> &sources)
{
    // Half a second between two cuts of the same recording is a removed pause or "um": converting
    // across it gives the model the whole sentence, and the clips skip it as before.
    constexpr drift::TimeUs kJoin = drift::kUsPerSecond / 2;
    QList<Source> sorted = sources;
    std::sort(sorted.begin(), sorted.end(), [](const Source &a, const Source &b) {
        if (a.original != b.original)
            return a.original < b.original;
        return a.stream != b.stream ? a.stream < b.stream : a.in < b.in;
    });
    QList<Window> out;
    for (const Source &s : std::as_const(sorted)) {
        if (!out.isEmpty() && out.last().original == s.original && out.last().stream == s.stream
            && s.in <= out.last().out + kJoin) {
            out.last().out = std::max(out.last().out, s.out);
            continue;
        }
        out.append(Window{s.original, s.stream, s.in, s.out, s.assetId, {}});
    }
    return out;
}

void AccentController::refreshTargets()
{
    QVariantList out;
    const QList<drift::Track> &tracks = m_app->m_project.tracks();
    if (canImprove(m_app->m_selectedTrack, m_app->m_selectedClip)) {
        const drift::Clip &clip = tracks.at(m_app->m_selectedTrack).clips.at(m_app->m_selectedClip);
        const drift::Clip *heard = heardClip(m_app->m_project, clip);
        const QString name = clip.name.isEmpty() ? QFileInfo(heard->path).fileName() : clip.name;
        out.append(QVariantMap{{QStringLiteral("value"), QStringLiteral("clip")},
                               {QStringLiteral("label"), tr("Selected clip: %1").arg(name)},
                               {QStringLiteral("clips"), 1}});
    }
    // Sound tracks first, then videos that still play their own sound; numbered as the headers are.
    for (const drift::TrackType type : {drift::TrackType::Audio, drift::TrackType::Video}) {
        int ordinal = 0;
        for (int t = 0; t < tracks.size(); ++t) {
            if (tracks.at(t).type != type)
                continue;
            ++ordinal;
            int clips = 0;
            for (int c = 0; c < tracks.at(t).clips.size(); ++c)
                clips += carriesSound(tracks.at(t).clips.at(c)) && canImprove(t, c);
            if (clips == 0)
                continue;
            const QString name = !tracks.at(t).name.isEmpty() ? tracks.at(t).name
                                 : type == drift::TrackType::Audio ? tr("Audio %1").arg(ordinal)
                                                                   : tr("Video %1").arg(ordinal);
            out.append(QVariantMap{{QStringLiteral("value"), QLatin1String(kTrackPrefix) + QString::number(t)},
                                   {QStringLiteral("label"), clips == 1 ? tr("%1 (1 clip)").arg(name)
                                                                        : tr("%1 (%2 clips)").arg(name).arg(clips)},
                                   {QStringLiteral("clips"), clips}});
        }
    }
    // Emitted even when the list reads the same: "clip" may be another clip now.
    m_targets = out;
    emit targetsChanged();
}

// ---- words -----------------------------------------------------------------------------------

QVariantList AccentController::words() const
{
    QVariantList out;
    for (const WordRef &ref : m_wordRefs) {
        const auto it = m_heard.constFind(ref.key);
        if (it == m_heard.constEnd() || ref.phrase >= it->phrases.size())
            continue;
        const int seconds = int(ref.at);
        out.append(QVariantMap{
            {QStringLiteral("time"), QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'))},
            {QStringLiteral("text"), it->phrases.at(ref.phrase).text}});
    }
    return out;
}

void AccentController::showWords(const QString &target)
{
    m_wordsTarget = target;
    m_wordRefs.clear();
    double before = 0;
    for (const Window &w : windowsOf(collect(target))) {
        const QString key = w.key();
        const QList<Phrase> phrases = m_heard.value(key).phrases;
        for (int i = 0; i < phrases.size(); ++i)
            m_wordRefs.append(WordRef{key, i, before + phrases.at(i).start});
        before += drift::usToSeconds(w.out - w.in);
    }
    emit wordsChanged();
}

void AccentController::setWord(int index, const QString &text)
{
    if (index < 0 || index >= m_wordRefs.size())
        return;
    const WordRef &ref = m_wordRefs.at(index);
    // No wordsChanged: the field being typed in would lose its cursor.
    if (auto it = m_heard.find(ref.key); it != m_heard.end() && ref.phrase < it->phrases.size())
        it->phrases[ref.phrase].text = text.simplified();
}

// ---- running ---------------------------------------------------------------------------------

void AccentController::say(const QString &message, bool failed, bool otherLanguage)
{
    m_message = message;
    m_failed = failed;
    m_otherLanguage = otherLanguage;
    emit messageChanged();
}

bool AccentController::refuse(const QString &message, bool otherLanguage)
{
    say(message, true, otherLanguage);
    m_app->setLastMessage(message, QStringLiteral("warning"));
    return false;
}

void AccentController::setProgress(double fraction, const QString &status)
{
    m_progress = std::clamp(fraction, 0.0, 1.0);
    if (!status.isEmpty())
        m_status = status;
    emit progressChanged();
}

void AccentController::cancel()
{
    if (!running())
        return;
    setProgress(m_progress, tr("Stopping…"));
    m_app->jobRegistry()->cancel(m_jobId);
}

bool AccentController::improve(const QString &target, const QString &accentId, bool anyLanguage)
{
    return start(target, accentId, anyLanguage, false);
}

bool AccentController::improveClip(int trackIndex, int clipIndex, const QString &accentId, bool anyLanguage)
{
    return start(targetForClip(trackIndex, clipIndex), accentId, anyLanguage, false);
}

bool AccentController::readWords(const QString &target, const QString &accentId, bool anyLanguage)
{
    return start(target, accentId, anyLanguage, true);
}

bool AccentController::start(const QString &asked, const QString &accentId, bool anyLanguage, bool wordsOnly)
{
    // The selection may move while the job runs; the job stays with this clip.
    const QString target = resolved(asked);
    if (running())
        return refuse(tr("An accent is already being improved."));
    if (drift::safemode::active())
        return refuse(tr("AI tools are off in safe mode. Restart normally to use them."));
    if (drift::lowspec::active() && !m_testing)
        return refuse(tr("Local AI is off in compatibility mode: this computer is below Dafin's recommended specs. "
                         "Settings › Performance › Low-spec mode turns it back on."));
    const Accent *chosen = accent(accentId);
    if (!chosen)
        return refuse(tr("Choose an accent first."));
    QList<Source> sources = collect(target);
    if (sources.isEmpty())
        return refuse(tr("Select a voice recording on the timeline first."));
    if (!isReady(accentId))
        return refuse(tr("Download the %1 accent first.").arg(chosen->name));
    const Tools t = tools();
    const Melody melody = melodyFor(*chosen);
    const double vram = m_vramGb ? m_vramGb() : 0.0;
    const double ram = m_ramGb ? m_ramGb() : 0.0;
    const Place place = placeFor(*chosen, melody, t.graphics, vram, ram);
    if (place == Place::TooSmall && !wordsOnly)
        return refuse(tr("The %1 accent is too big for this computer.").arg(chosen->name));

    QList<Window> windows = windowsOf(sources);
    for (Window &w : windows) {
        if (!QFileInfo(w.original).isFile())
            return refuse(tr("The recording %1 is missing.").arg(QFileInfo(w.original).fileName()));
        if (wordsOnly)
            continue;
        w.file = drift::newDenoisePath(QStringLiteral("-accent"));
        if (w.file.isEmpty())
            return refuse(tr("Could not create an output file."));
    }

    // Same reason as the other audio jobs: playback would drive the decoders from a second thread.
    m_app->setPlaying(false);
    say({}, false);
    setProgress(0.0, tr("Reading the recording…"));

    struct Shared
    {
        QHash<QString, Heard> heard;
        QString otherLanguage;
    };
    const auto shared = std::make_shared<Shared>();
    for (const Window &w : std::as_const(windows)) {
        const auto it = m_heard.constFind(w.key());
        // Told to go on in this accent's language, words heard in another one are heard again.
        if (it != m_heard.constEnd() && (!anyLanguage || it->language == chosen->language))
            shared->heard.insert(w.key(), *it);
    }
    Transcriber hear = m_transcriber;
    if (!hear) {
        hear = [](const std::vector<float> &pcm, const std::function<bool(double, const QString &)> &progress,
                  const QString &language) {
            drift::WhisperResult r = drift::WhisperTranscriber::instance().transcribe(pcm, progress, language);
            return r;
        };
    }
    const bool testing = m_testing;
    const Accent a = *chosen;
    const QPointer<AccentController> self(this);
    m_jobId = m_app->jobRegistry()->start(
        QStringLiteral("improve-accent"), a.id, JobRegistry::Lane::Model,
        [self, shared, windows, hear, a, melody, t, place, anyLanguage, wordsOnly, testing](JobContext &ctx) {
            const auto report = [&ctx, self](double fraction, const QString &status) {
                ctx.progress(fraction, status);
                QMetaObject::invokeMethod(
                    self,
                    [self, fraction, status] {
                        if (self && self->running())
                            self->setProgress(fraction, status);
                    },
                    Qt::QueuedConnection);
            };
            const auto stopped = [&ctx] { return ctx.cancelled(); };

            // What is said, unless it was heard before (and maybe corrected).
            const double hearing = a.neutral ? 0.0 : wordsOnly ? 1.0 : 0.2;
            if (!a.neutral) {
                bool loaded = false;
                QString error;
                for (int i = 0; i < windows.size() && error.isEmpty() && !stopped(); ++i) {
                    const Window &w = windows.at(i);
                    if (shared->heard.contains(w.key()))
                        continue;
                    const std::vector<float> pcm =
                        readRecording(w.original, w.stream, w.in, w.out, drift::kSpeechSampleRate, stopped);
                    loaded = true;
                    const drift::WhisperResult r = hear(
                        pcm,
                        [&](double f, const QString &) {
                            report(hearing * (i + f) / double(windows.size()), AccentController::tr("Listening to the words…"));
                            return !stopped();
                        },
                        anyLanguage ? a.language : QString());
                    if (r.cancelled || stopped())
                        break;
                    if (!r.ok)
                        error = r.error.isEmpty() ? AccentController::tr("The words could not be recognised.") : r.error;
                    const Heard heard{anyLanguage ? a.language : r.language, phrasesFromCues(r.cues)};
                    shared->heard.insert(w.key(), heard);
                }
                // Up to 750 MB, and the next model needs the room.
                if (loaded && !testing)
                    drift::WhisperTranscriber::instance().unload();
                if (error.isEmpty() && !anyLanguage) {
                    for (const Window &w : windows) {
                        const Heard heard = shared->heard.value(w.key());
                        if (!heard.phrases.isEmpty() && !heard.language.isEmpty() && heard.language != a.language) {
                            shared->otherLanguage = heard.language;
                            error = AccentController::tr("This recording sounds like %1, and the %2 accent is for %3.")
                                        .arg(languageName(heard.language), a.name, languageName(a.language));
                            break;
                        }
                    }
                }
                if (!error.isEmpty()) {
                    ctx.fail(QStringLiteral("accent_failed"), error);
                    return;
                }
            }
            if (stopped() || wordsOnly) {
                ctx.succeed({});
                return;
            }

            QList<Recording> recordings;
            for (const Window &w : windows) {
                Recording r;
                r.pcm = readRecording(w.original, w.stream, w.in, w.out, kRate, stopped);
                // A short clip has too little of the voice to copy: listen around it too.
                if (!a.neutral && w.out - w.in < 10 * drift::kUsPerSecond) {
                    r.sample = trimmed(readRecording(w.original, w.stream,
                                                     std::max<drift::TimeUs>(0, w.in - 15 * drift::kUsPerSecond),
                                                     w.out + 15 * drift::kUsPerSecond, kRate, stopped),
                                       kRate);
                }
                r.phrases = shared->heard.value(w.key()).phrases;
                recordings.append(std::move(r));
            }
            if (stopped())
                return;
            const QString error = convert(
                a, melody, t, place, recordings,
                [&](double f, const QString &status) { report(hearing + (0.98 - hearing) * f, status); }, stopped);
            if (error == QLatin1String("cancelled"))
                return;
            if (!error.isEmpty()) {
                ctx.fail(QStringLiteral("accent_failed"), error);
                return;
            }
            for (int i = 0; i < windows.size(); ++i) {
                drift::AudioFileWriter writer;
                QString problem;
                // Both channels the same: a mono file is played 3 dB down, so the recording would come
                // back quieter than it was.
                const std::vector<float> &made = recordings.at(i).made;
                std::vector<float> stereo(made.size() * 2);
                for (size_t n = 0; n < made.size(); ++n)
                    stereo[n * 2] = stereo[n * 2 + 1] = made[n];
                if (!writer.open(windows.at(i).file, kRate, 2, &problem)
                    || !writer.writeFrames(stereo.data(), int(made.size()), &problem) || !writer.finish(&problem)) {
                    writer.abort();
                    ctx.fail(QStringLiteral("accent_failed"),
                             problem.isEmpty() ? AccentController::tr("Could not write the new recording.") : problem);
                    return;
                }
                writeOrigin(windows.at(i).file,
                            Origin{windows.at(i).original, windows.at(i).stream, windows.at(i).in, windows.at(i).assetId},
                            a.id);
            }
            ctx.succeed({});
        },
        [self, shared, sources, windows, target, a, wordsOnly](const QJsonObject &job) {
            const auto drop = [&windows] {
                for (const Window &w : windows) {
                    if (!w.file.isEmpty()) {
                        QFile::remove(w.file);
                        QFile::remove(originFile(w.file));
                    }
                }
            };
            if (!self) {
                drop();
                return QJsonObject{};
            }
            self->m_jobId.clear();
            for (auto it = shared->heard.constBegin(); it != shared->heard.constEnd(); ++it) {
                // The other language's words would be read out as they are; hear them again if asked to.
                if (shared->otherLanguage.isEmpty() || it->language != shared->otherLanguage)
                    self->m_heard.insert(it.key(), it.value());
            }
            if (!a.neutral)
                self->showWords(target);

            const QJsonObject error = job.value(QStringLiteral("error")).toObject();
            const bool cancelled = error.value(QStringLiteral("code")).toString() == QLatin1String("cancelled");
            bool ok = job.value(QStringLiteral("ok")).toBool();
            QString message = ok ? QString() : cancelled ? tr("Cancelled. Nothing was changed.")
                                                         : error.value(QStringLiteral("message")).toString();
            if (ok && wordsOnly)
                message = self->m_wordRefs.isEmpty() ? tr("No words were found in this recording.")
                                                     : tr("Check the words, then press Improve accent.");
            else if (ok)
                ok = self->land(sources, windows, a.name, &message);
            // A video's sound is a clip of its own now, and the selected one: its words stay on show.
            if (ok && !wordsOnly && !a.neutral && target.startsWith(QLatin1String("clip:")))
                self->showWords(self->resolved(QStringLiteral("clip")));
            if (!ok)
                drop();
            self->setProgress(ok ? 1.0 : 0.0, message);
            self->say(message, !ok && !cancelled, !shared->otherLanguage.isEmpty());
            emit self->runningChanged();
            if (!wordsOnly || !ok) {
                self->m_app->setLastMessage(message, ok ? QStringLiteral("success")
                                                        : cancelled ? QStringLiteral("info") : QStringLiteral("error"));
            }
            emit self->finished(ok, message);
            QJsonObject result{{QStringLiteral("message"), message}};
            if (!shared->otherLanguage.isEmpty())
                result.insert(QStringLiteral("language"), shared->otherLanguage);
            return result;
        });
    if (m_jobId.isEmpty())
        return refuse(tr("Could not start the accent engine."));
    emit runningChanged();
    return true;
}

bool AccentController::land(const QList<Source> &sources, const QList<Window> &windows, const QString &accentName,
                            QString *message)
{
    drift::Project &project = m_app->m_project;
    const drift::Project before = project;
    int done = 0;
    QString lastId;
    for (const Source &s : sources) {
        int track = -1, index = -1;
        if (!findClip(project, s.clipId, &track, &index))
            continue;
        const drift::Clip &now = project.tracks().at(track).clips.at(index);
        // Trimmed or replaced while the job ran: the new file no longer fits it.
        if (now.path != s.path || now.srcIn != s.srcIn || now.srcOut != s.srcOut)
            continue;
        const auto window = std::find_if(windows.begin(), windows.end(), [&s](const Window &w) {
            return w.original == s.original && w.stream == s.stream && w.in <= s.in && s.out <= w.out;
        });
        if (window == windows.end())
            continue;
        if (now.type == drift::ClipType::Video) {
            const QString videoId = now.id;
            const drift::Clip *companion = nullptr;
            // Separating inserts a track, which can shift indices: look the video up again by id.
            if (drift::appcontroller_detail::detachEmbeddedAudioFromVideo(project, m_app->m_assetLibrary, track, index)
                && findClip(project, videoId, &track, &index))
                companion = heardClip(project, project.tracks().at(track).clips.at(index));
            if (!companion || companion->type != drift::ClipType::Audio
                || !findClip(project, companion->id, &track, &index)) {
                project = before;
                *message = tr("Could not separate the video's sound.");
                return false;
            }
        }
        // Everything stays (timing, link, volume dots, fades, effects) but the media.
        drift::Clip &clip = project.tracks()[track].clips[index];
        clip.path = window->file;
        clip.assetId.clear();
        clip.audioStreamIndex = 0;
        clip.thumbnailPath.clear();
        clip.filmstripPath.clear();
        clip.srcIn = s.in - window->in;
        clip.srcOut = s.out - window->in;
        lastId = clip.id;
        ++done;
    }
    if (done == 0) {
        *message = tr("The clip changed while it was processed. Try again.");
        return false;
    }
    *message = done < sources.size()
                   ? tr("Accent improved (%1) on %2 of %3 clips; the others changed meanwhile.")
                         .arg(accentName).arg(done).arg(sources.size())
               : done == 1 ? tr("Accent improved: %1").arg(accentName)
                           : tr("Accent improved on %1 clips: %2").arg(done).arg(accentName);
    m_app->pushProjectEdit(before, tr("Improve accent"));
    m_app->finishEdit(*message);
    int track = -1, index = -1;
    if (done == 1 && findClip(project, lastId, &track, &index))
        m_app->selectClip(track, index);
    return true;
}

// ---- back to the original ----------------------------------------------------------------------

bool AccentController::canRestore(const QString &target) const
{
    const QList<Source> sources = collect(target);
    return std::any_of(sources.begin(), sources.end(), [](const Source &s) { return s.original != s.path; });
}

bool AccentController::restore(const QString &target)
{
    if (running())
        return refuse(tr("An accent is already being improved."));
    drift::Project &project = m_app->m_project;
    const drift::Project before = project;
    int done = 0;
    for (const Source &s : collect(target)) {
        int track = -1, index = -1;
        if (s.original == s.path || !findClip(project, s.clipId, &track, &index))
            continue;
        drift::Clip &clip = project.tracks()[track].clips[index];
        clip.path = s.original;
        clip.audioStreamIndex = s.stream;
        clip.assetId = project.asset(s.assetId) ? s.assetId : QString();
        clip.thumbnailPath.clear();
        clip.filmstripPath.clear();
        clip.srcIn = s.in;
        clip.srcOut = s.out;
        ++done;
    }
    if (done == 0)
        return refuse(tr("This clip already plays the original recording."));
    m_app->pushProjectEdit(before, tr("Use the original recording"));
    const QString message = tr("The original recording is back.");
    m_app->finishEdit(message);
    say(message, false);
    return true;
}

#include "moc_AccentController.cpp"
