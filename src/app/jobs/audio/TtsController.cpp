#include "app/jobs/audio/TtsController.h"

#include "app/editor/AppController.h"
#include "app/jobs/JobRegistry.h"
#include "app/jobs/audio/VoiceLibrary.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/encode/writers/AudioFileWriter.h"
#include "engine/ml/runtime/OrtRuntime.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QPointer>
#include <QRandomGenerator>
#include <QSettings>
#include <QUrl>
#include <QUuid>

#include <memory>

namespace {

QString slugFor(const QString &text)
{
    QString slug;
    for (const QChar c : text.toLower()) {
        if (c.isLetterOrNumber())
            slug.append(c);
        else if (!slug.isEmpty() && !slug.endsWith(QLatin1Char('-')))
            slug.append(QLatin1Char('-'));
        if (slug.size() >= 24)
            break;
    }
    while (slug.endsWith(QLatin1Char('-')))
        slug.chop(1);
    return slug.isEmpty() ? QStringLiteral("speech") : slug;
}

QString speechPath(const QString &text)
{
    return QDir(drift::generatedAudioDir())
        .filePath(QStringLiteral("tts-chatterbox-%1-%2.flac")
                      .arg(slugFor(text), QUuid::createUuid().toString(QUuid::Id128).left(8)));
}

QString jobError(const QJsonObject &job)
{
    const QJsonObject error = job.value(QStringLiteral("error")).toObject();
    return error.value(QStringLiteral("code")).toString() == QLatin1String("cancelled")
               ? QString()
               : error.value(QStringLiteral("message")).toString();
}

struct CueSpeech
{
    QString path;
    QString text;
    drift::TimeUs startUs = 0;
    double cueSeconds = 0.0;
    double speechSeconds = 0.0;
};

} // namespace

TtsController::TtsController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
{
    m_poll.setInterval(150);
    connect(&m_poll, &QTimer::timeout, this, &TtsController::pollJob);
    refreshAvailability();
}

void TtsController::refreshAvailability()
{
    const bool now = !drift::resolveChatterboxModelDir().isEmpty() && drift::ort::available();
    if (now == m_available)
        return;
    m_available = now;
    emit availableChanged();
}

QString TtsController::lastVoice() const
{
    return QSettings().value(QStringLiteral("tts/voice"), QStringLiteral("default")).toString();
}

QString TtsController::lastLanguage() const
{
    return QSettings().value(QStringLiteral("tts/language"), QStringLiteral("en")).toString();
}

double TtsController::lastExaggeration() const
{
    return QSettings().value(QStringLiteral("tts/exaggeration"), 0.5).toDouble();
}

void TtsController::remember(const QString &voiceId, const QString &lang, double exaggeration)
{
    QSettings settings;
    settings.setValue(QStringLiteral("tts/voice"), voiceId);
    settings.setValue(QStringLiteral("tts/language"), lang);
    settings.setValue(QStringLiteral("tts/exaggeration"), exaggeration);
    emit lastUsedChanged();
}

TtsController::~TtsController()
{
    for (const Take &take : std::as_const(m_takes))
        QFile::remove(take.path);
}

double TtsController::lastPace() const
{
    return QSettings().value(QStringLiteral("tts/pace"), 1.0).toDouble();
}

int TtsController::lastLinePauseMs() const
{
    return QSettings().value(QStringLiteral("tts/linePauseMs"), drift::SpeechOptions{}.linePauseMs).toInt();
}

QString TtsController::pronunciations() const
{
    return QSettings().value(QStringLiteral("tts/pronunciations")).toString();
}

void TtsController::setPronunciations(const QString &rules)
{
    if (rules == pronunciations())
        return;
    QSettings().setValue(QStringLiteral("tts/pronunciations"), rules);
    emit pronunciationsChanged();
}

QStringList TtsController::takes() const
{
    QStringList out;
    for (const Take &take : m_takes)
        out << QUrl::fromLocalFile(take.path).toString();
    return out;
}

drift::SpeechOptions TtsController::speechOptions(const QVariantMap &options)
{
    drift::SpeechOptions out;
    out.pace = std::clamp(options.value(QStringLiteral("pace"), out.pace).toDouble(), 0.5, 2.0);
    out.linePauseMs = std::clamp(options.value(QStringLiteral("linePauseMs"), out.linePauseMs).toInt(), 0, 10000);
    return out;
}

void TtsController::rememberDelivery(const drift::SpeechOptions &options)
{
    QSettings settings;
    settings.setValue(QStringLiteral("tts/pace"), options.pace);
    settings.setValue(QStringLiteral("tts/linePauseMs"), options.linePauseMs);
    emit lastUsedChanged();
}

QVariantList TtsController::languageOptions() const
{
    QVariantList out;
    for (const QString &code : drift::ChatterboxTts::supportedLanguages()) {
        out.append(QVariantMap{{QStringLiteral("code"), code},
                               {QStringLiteral("label"), QLocale::languageToString(QLocale(code).language())}});
    }
    return out;
}

bool TtsController::ensureLoaded(QString *err)
{
    if (m_loaded.load())
        return true;
    m_loading.store(true);
    const bool ok = m_engine.load(err);
    m_loaded.store(ok);
    m_loading.store(false);
    return ok;
}

void TtsController::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void TtsController::pollJob()
{
    if (m_shownLoaded != m_loaded.load() || m_shownLoading != m_loading.load()) {
        m_shownLoaded = m_loaded.load();
        m_shownLoading = m_loading.load();
        emit loadStateChanged();
    }
    if (!m_jobId.isEmpty()) {
        const QJsonObject job = m_app->m_jobs->job(m_jobId);
        const double progress = job.value(QStringLiteral("progress")).toDouble();
        if (!qFuzzyCompare(1.0 + progress, 1.0 + m_progress)) {
            m_progress = progress;
            emit progressChanged();
        }
        const QString status = job.value(QStringLiteral("status")).toString();
        if (!status.isEmpty())
            setStatus(status);
    }
    if (m_jobId.isEmpty() && m_loadJobId.isEmpty() && !m_loading.load())
        m_poll.stop();
}

void TtsController::endJob()
{
    m_jobId.clear();
    m_running = false;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    pollJob();
}

void TtsController::warmUp()
{
    if (!m_available || m_loaded.load() || m_loading.load() || !m_loadJobId.isEmpty())
        return;
    m_loading.store(true);
    const QPointer<TtsController> self(this);
    m_loadJobId = m_app->m_jobs->start(
        QStringLiteral("tts-load"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this](JobContext &ctx) {
            ctx.progress(0.0, QStringLiteral("Loading voice model…"));
            QString err;
            if (!ensureLoaded(&err))
                return ctx.fail(QStringLiteral("internal"), err);
            ctx.succeed({});
        },
        [self](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->m_loadJobId.clear();
            self->pollJob();
            if (!job.value(QStringLiteral("ok")).toBool())
                emit self->finished(false, jobError(job));
            return QJsonObject{};
        });
    m_poll.start();
    pollJob();
}

void TtsController::cancel()
{
    if (!m_jobId.isEmpty())
        m_app->m_jobs->cancel(m_jobId);
}

void TtsController::synthesize(JobContext &ctx, const QString &script, const QString &voiceId,
                               const QString &lang, double exaggeration,
                               const drift::SpeechOptions &options, const QString &path)
{
    QString err;
    ctx.progress(0.0, QStringLiteral("Loading voice model…"));
    if (!ensureLoaded(&err))
        return ctx.fail(QStringLiteral("internal"), err);
    if (ctx.cancelled())
        return;
    ctx.progress(0.02, QStringLiteral("Preparing voice…"));
    const auto voice = m_voices->conditioning(voiceId, &err);
    if (!voice)
        return ctx.fail(QStringLiteral("internal"), err);
    const std::vector<float> pcm = m_engine.synthesize(
        script, lang, *voice, static_cast<float>(exaggeration),
        [&ctx](double p) {
            ctx.progress(0.05 + 0.9 * p, QStringLiteral("Generating speech…"));
            return !ctx.cancelled();
        },
        &err, options);
    if (ctx.cancelled())
        return;
    if (pcm.empty())
        return ctx.fail(QStringLiteral("internal"), err.isEmpty() ? QStringLiteral("No speech was produced") : err);
    if (!VoiceLibrary::writeFlac24k(path, pcm, &err))
        return ctx.fail(QStringLiteral("internal"), err);
    ctx.succeed({});
}

QString TtsController::generate(const QString &text, const QString &voiceId, const QString &lang,
                                double exaggeration, bool place, double atSeconds, int track,
                                const QVariantMap &options)
{
    const QString script = text.trimmed();
    if (m_running || script.isEmpty())
        return {};
    if (!m_available) {
        emit finished(false, tr("Install the voice model first"));
        return {};
    }
    remember(voiceId, lang, exaggeration);
    // An empty map (the assistant's tools) reads with the defaults and leaves the sliders alone.
    const drift::SpeechOptions delivery = speechOptions(options);
    if (!options.isEmpty())
        rememberDelivery(delivery);
    const QString spokenText = drift::applyPronunciations(script, pronunciations());
    const QString path = speechPath(script);
    const QString voiceName = m_voices->nameFor(voiceId);
    const QJsonObject generator{{QStringLiteral("engine"), QStringLiteral("chatterbox")},
                                {QStringLiteral("voice"), voiceName},
                                {QStringLiteral("lang"), lang},
                                {QStringLiteral("exaggeration"), exaggeration},
                                {QStringLiteral("pace"), delivery.pace},
                                {QStringLiteral("text"), script}};
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this, spokenText, voiceId, lang, exaggeration, delivery, path](JobContext &ctx) {
            synthesize(ctx, spokenText, voiceId, lang, exaggeration, delivery, path);
        },
        [self, path, generator, place, atSeconds, track](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                QFile::remove(path);
                const QString message = jobError(job);
                self->setStatus(message.isEmpty() ? tr("Cancelled") : message);
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            const AppController::GeneratedAudioImport imported = self->m_app->importGeneratedAudio(
                path, generator, place, atSeconds >= 0.0 ? atSeconds : self->m_app->playheadSeconds(), track);
            if (!imported.ok) {
                self->setStatus(imported.error);
                emit self->finished(false, imported.error);
                return QJsonObject{};
            }
            self->setStatus(place ? tr("Speech added to the timeline") : tr("Speech added to the media bin"));
            emit self->finished(true, self->m_status);
            QJsonObject result{{QStringLiteral("asset"), imported.assetId}, {QStringLiteral("path"), path}};
            if (imported.durationSeconds >= 0.0)
                result.insert(QStringLiteral("duration"), imported.durationSeconds);
            if (!imported.clipId.isEmpty())
                result.insert(QStringLiteral("clip"), imported.clipId);
            return result;
        });
    m_poll.start();
    return m_jobId;
}

QString TtsController::voiceoverFromSubtitles(int trackIndex, int clipIndex, const QString &voiceId,
                                              const QString &lang, double exaggeration)
{
    if (m_running)
        return {};
    if (!m_available) {
        emit finished(false, tr("Install the voice model first"));
        return {};
    }
    if (!m_app->isValidClipIndex(trackIndex, clipIndex)
        || m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Subtitle) {
        emit finished(false, tr("Select a subtitle clip first"));
        return {};
    }
    const drift::Clip &clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const drift::TimeUs clipStartUs = clip.timelineStart;
    auto lines = std::make_shared<QList<CueSpeech>>();
    for (const drift::SubtitleCue &cue : clip.subtitleCues) {
        const QString text = cue.text.simplified();
        if (text.isEmpty())
            continue;
        lines->append({speechPath(text), text, cue.startUs, drift::usToSeconds(cue.endUs - cue.startUs), 0.0});
    }
    if (lines->isEmpty()) {
        emit finished(false, tr("This subtitle clip has no text to speak"));
        return {};
    }
    remember(voiceId, lang, exaggeration);
    const QString voiceName = m_voices->nameFor(voiceId);
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    const QString rules = pronunciations();
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this, lines, voiceId, lang, exaggeration, rules](JobContext &ctx) {
            QString err;
            ctx.progress(0.0, QStringLiteral("Loading voice model…"));
            if (!ensureLoaded(&err))
                return ctx.fail(QStringLiteral("internal"), err);
            if (ctx.cancelled())
                return;
            ctx.progress(0.02, QStringLiteral("Preparing voice…"));
            const auto voice = m_voices->conditioning(voiceId, &err);
            if (!voice)
                return ctx.fail(QStringLiteral("internal"), err);
            const int count = static_cast<int>(lines->size());
            for (int i = 0; i < count; ++i) {
                CueSpeech &line = (*lines)[i];
                const std::vector<float> pcm = m_engine.synthesize(
                    drift::applyPronunciations(line.text, rules), lang, *voice, static_cast<float>(exaggeration),
                    [&ctx, i, count](double p) {
                        ctx.progress(0.05 + 0.95 * (i + p) / count,
                                     QStringLiteral("Speaking line %1 of %2…").arg(i + 1).arg(count));
                        return !ctx.cancelled();
                    },
                    &err);
                if (ctx.cancelled())
                    return;
                if (pcm.empty())
                    return ctx.fail(QStringLiteral("internal"),
                                    err.isEmpty() ? QStringLiteral("No speech was produced") : err);
                if (!VoiceLibrary::writeFlac24k(line.path, pcm, &err))
                    return ctx.fail(QStringLiteral("internal"), err);
                line.speechSeconds = static_cast<double>(pcm.size()) / drift::ChatterboxTts::kSampleRate;
            }
            ctx.succeed({});
        },
        [self, lines, lang, exaggeration, voiceName, clipStartUs](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                for (const CueSpeech &line : std::as_const(*lines))
                    QFile::remove(line.path);
                const QString message = jobError(job);
                self->setStatus(message.isEmpty() ? tr("Cancelled") : message);
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            QList<AppController::GeneratedAudioPlacement> placements;
            int longer = 0;
            for (const CueSpeech &line : std::as_const(*lines)) {
                const QJsonObject generator{{QStringLiteral("engine"), QStringLiteral("chatterbox")},
                                            {QStringLiteral("voice"), voiceName},
                                            {QStringLiteral("lang"), lang},
                                            {QStringLiteral("exaggeration"), exaggeration},
                                            {QStringLiteral("text"), line.text}};
                if (!self->m_app->importGeneratedAudio(line.path, generator, false, 0.0, -1).ok)
                    continue;
                placements.append({line.path, drift::usToSeconds(clipStartUs + line.startUs)});
                if (line.speechSeconds > line.cueSeconds)
                    ++longer;
            }
            const int placed = self->m_app->placeGeneratedAudioOnNewTracks(placements, tr("Generate voiceover"));
            if (placed == 0) {
                self->setStatus(tr("Could not add the voiceover"));
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            QString message = tr("Generated %n line(s)", nullptr, placed);
            if (longer > 0)
                message += tr("; %n ran longer than their captions", nullptr, longer);
            self->setStatus(message);
            emit self->finished(true, message);
            return QJsonObject{{QStringLiteral("placed"), placed}, {QStringLiteral("longer"), longer}};
        });
    m_poll.start();
    return m_jobId;
}

QString TtsController::takeKeyFor(const QString &text, const QString &voiceId, const QString &lang,
                                  double exaggeration, const drift::SpeechOptions &options) const
{
    return QStringList{text.trimmed(), voiceId, lang, QString::number(exaggeration, 'f', 3),
                       QString::number(options.pace, 'f', 3), QString::number(options.linePauseMs),
                       pronunciations()}
        .join(QChar(0x1f));
}

void TtsController::dropTakes()
{
    m_takesKey.clear();
    if (m_takes.isEmpty())
        return;
    for (const Take &take : std::as_const(m_takes))
        QFile::remove(take.path);
    m_takes.clear();
    emit takesChanged();
}

QString TtsController::preview(const QString &text, const QString &voiceId, const QString &lang,
                               double exaggeration, const QVariantMap &options)
{
    const QString script = text.trimmed();
    if (m_running || script.isEmpty())
        return {};
    if (!m_available) {
        emit finished(false, tr("Install the voice model first"));
        return {};
    }
    remember(voiceId, lang, exaggeration);
    drift::SpeechOptions delivery = speechOptions(options);
    rememberDelivery(delivery);
    const QString key = takeKeyFor(script, voiceId, lang, exaggeration, delivery);
    if (key != m_takesKey)
        dropTakes();
    // The first take is the model's most likely reading; the next ones stray from it.
    if (!m_takes.isEmpty())
        delivery.seed = QRandomGenerator::global()->bounded(1u, 0x7fffffffu);
    const QString spokenText = drift::applyPronunciations(script, pronunciations());
    const QString path = speechPath(script);
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts-preview"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this, spokenText, voiceId, lang, exaggeration, delivery, path](JobContext &ctx) {
            synthesize(ctx, spokenText, voiceId, lang, exaggeration, delivery, path);
        },
        [self, path, key, seed = delivery.seed](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                QFile::remove(path);
                const QString message = jobError(job);
                self->setStatus(message.isEmpty() ? tr("Cancelled") : message);
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            while (self->m_takes.size() >= kMaxTakes)
                QFile::remove(self->m_takes.takeFirst().path);
            self->m_takes.append({path, seed});
            self->m_takesKey = key;
            emit self->takesChanged();
            self->setStatus(tr("Preview ready"));
            emit self->previewReady(QUrl::fromLocalFile(path).toString());
            return QJsonObject{{QStringLiteral("path"), path}};
        });
    m_poll.start();
    return m_jobId;
}

QString TtsController::insertAtPlayhead(const QString &text, const QString &voiceId,
                                        const QString &lang, double exaggeration,
                                        const QVariantMap &options, int take)
{
    const QString script = text.trimmed();
    if (m_running || script.isEmpty())
        return {};
    const drift::SpeechOptions delivery = speechOptions(options);
    if (take >= 0 && take < m_takes.size() && QFile::exists(m_takes.at(take).path)
        && m_takesKey == takeKeyFor(script, voiceId, lang, exaggeration, delivery)) {
        // The project gets its own copy, so the take can still be heard and inserted again.
        const QString path = speechPath(script);
        if (!QFile::copy(m_takes.at(take).path, path)) {
            setStatus(tr("Could not add the voiceover"));
            emit finished(false, m_status);
            return {};
        }
        const QJsonObject generator{{QStringLiteral("engine"), QStringLiteral("chatterbox")},
                                    {QStringLiteral("voice"), m_voices->nameFor(voiceId)},
                                    {QStringLiteral("lang"), lang},
                                    {QStringLiteral("exaggeration"), exaggeration},
                                    {QStringLiteral("pace"), delivery.pace},
                                    {QStringLiteral("seed"), qint64(m_takes.at(take).seed)},
                                    {QStringLiteral("text"), script}};
        const AppController::GeneratedAudioImport imported = m_app->importGeneratedAudio(
            path, generator, true, m_app->playheadSeconds(), -1);
        if (!imported.ok) {
            QFile::remove(path);
            setStatus(imported.error);
            emit finished(false, imported.error);
            return {};
        }
        setStatus(tr("Speech added to the timeline"));
        emit finished(true, m_status);
        return QStringLiteral("preview");
    }
    return generate(script, voiceId, lang, exaggeration, true, -1.0, -1,
                    {{QStringLiteral("pace"), delivery.pace},
                     {QStringLiteral("linePauseMs"), delivery.linePauseMs}});
}

#include "moc_TtsController.cpp"
