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
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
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

// Added to a finished message when marks were read plainly for want of a sample.
QString missingNote(const QStringList &missing)
{
    if (missing.isEmpty())
        return {};
    return TtsController::tr(" Read plainly where this voice has no sample: %1.").arg(missing.join(QStringLiteral(", ")));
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

std::vector<float> TtsController::speak(JobContext &ctx, const QString &script, const QString &voiceId,
                                        const QString &lang, double exaggeration,
                                        const drift::SpeechOptions &options, const QString &rules,
                                        double base, double span, const QString &status,
                                        QStringList *missing, QString *err)
{
    const QList<drift::ScriptPart> parts = drift::splitByTone(script);
    if (parts.isEmpty()) {
        *err = QStringLiteral("There is nothing to say in this script.");
        return {};
    }
    // Between two parts read from different samples, in the middle of a sentence.
    constexpr int kPartGapSamples = drift::ChatterboxTts::kSampleRate * 80 / 1000;
    QHash<QString, drift::VoiceConditioning> samples;
    std::vector<float> out;
    const int count = int(parts.size());
    for (int i = 0; i < count; ++i) {
        const drift::ScriptPart &part = parts.at(i);
        if (!samples.contains(part.sample)) {
            ctx.progress(base + span * i / count, QStringLiteral("Preparing voice…"));
            auto voice = m_voices->conditioning(voiceId, err, part.sample);
            if (!voice && !part.sample.isEmpty()) {
                const int index = drift::speechToneIndex(part.sample);
                const QString label = QString::fromUtf8(drift::speechTones()[size_t(index)].label);
                if (missing && !missing->contains(label))
                    missing->append(label);
                err->clear();
                voice = m_voices->conditioning(voiceId, err);
            }
            if (!voice)
                return {};
            samples.insert(part.sample, *voice);
            if (ctx.cancelled())
                return {};
        }
        std::vector<float> pcm = m_engine.synthesize(
            drift::applyPronunciations(part.text, rules), lang, samples.value(part.sample),
            static_cast<float>(exaggeration),
            [&ctx, base, span, i, count, &status](double p) {
                ctx.progress(base + span * (i + p) / count, status);
                return !ctx.cancelled();
            },
            err, options);
        if (ctx.cancelled() || pcm.empty())
            return {};
        if (!out.empty())
            out.insert(out.end(), size_t(kPartGapSamples), 0.0f);
        out.insert(out.end(), pcm.begin(), pcm.end());
    }
    return out;
}

void TtsController::synthesize(JobContext &ctx, const QString &script, const QString &voiceId,
                               const QString &lang, double exaggeration,
                               const drift::SpeechOptions &options, const QString &rules,
                               const QString &path, QStringList *missing)
{
    QString err;
    ctx.progress(0.0, QStringLiteral("Loading voice model…"));
    if (!ensureLoaded(&err))
        return ctx.fail(QStringLiteral("internal"), err);
    if (ctx.cancelled())
        return;
    const std::vector<float> pcm = speak(ctx, script, voiceId, lang, exaggeration, options, rules, 0.02,
                                         0.95, QStringLiteral("Generating speech…"), missing, &err);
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
    const QString rules = pronunciations();
    const QString plain = drift::plainSpeechText(script).trimmed();
    const QString path = speechPath(plain);
    const QString voiceName = m_voices->nameFor(voiceId);
    QJsonObject generator{{QStringLiteral("engine"), QStringLiteral("chatterbox")},
                          {QStringLiteral("voice"), voiceName},
                          {QStringLiteral("lang"), lang},
                          {QStringLiteral("exaggeration"), exaggeration},
                          {QStringLiteral("pace"), delivery.pace},
                          {QStringLiteral("text"), plain}};
    if (plain != script)
        generator.insert(QStringLiteral("script"), script);
    auto missing = std::make_shared<QStringList>();
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this, script, voiceId, lang, exaggeration, delivery, rules, path, missing](JobContext &ctx) {
            synthesize(ctx, script, voiceId, lang, exaggeration, delivery, rules, path, missing.get());
        },
        [self, path, generator, place, atSeconds, track, missing](const QJsonObject &job) {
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
            self->setStatus((place ? tr("Speech added to the timeline") : tr("Speech added to the media bin"))
                            + missingNote(*missing));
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
    const QString rules = pronunciations();
    const QString path = speechPath(drift::plainSpeechText(script));
    auto missing = std::make_shared<QStringList>();
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts-preview"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this, script, voiceId, lang, exaggeration, delivery, rules, path, missing](JobContext &ctx) {
            synthesize(ctx, script, voiceId, lang, exaggeration, delivery, rules, path, missing.get());
        },
        [self, path, key, missing, seed = delivery.seed](const QJsonObject &job) {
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
            self->setStatus(tr("Preview ready") + missingNote(*missing));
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
        const QString plain = drift::plainSpeechText(script).trimmed();
        const QString path = speechPath(plain);
        if (!QFile::copy(m_takes.at(take).path, path)) {
            setStatus(tr("Could not add the voiceover"));
            emit finished(false, m_status);
            return {};
        }
        QJsonObject generator{{QStringLiteral("engine"), QStringLiteral("chatterbox")},
                              {QStringLiteral("voice"), m_voices->nameFor(voiceId)},
                              {QStringLiteral("lang"), lang},
                              {QStringLiteral("exaggeration"), exaggeration},
                              {QStringLiteral("pace"), delivery.pace},
                              {QStringLiteral("seed"), qint64(m_takes.at(take).seed)},
                              {QStringLiteral("text"), plain}};
        if (plain != script)
            generator.insert(QStringLiteral("script"), script);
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

QVariantList TtsController::toneCatalog() const
{
    QVariantList out;
    for (const drift::SpeechTone &tone : drift::speechTones()) {
        out.append(QVariantMap{{QStringLiteral("id"), QString::fromUtf8(tone.id)},
                               {QStringLiteral("label"), tr(tone.label)},
                               {QStringLiteral("family"), QString::fromUtf8(tone.family)},
                               {QStringLiteral("color"), QString::fromUtf8(tone.color)},
                               {QStringLiteral("style"), tone.style},
                               {QStringLiteral("hint"), tr(tone.hint)}});
    }
    return out;
}

QString TtsController::plainText(const QString &script) const
{
    return drift::plainSpeechText(script);
}

QStringList TtsController::missingTones(const QString &script, const QString &voiceId) const
{
    const QStringList have = m_voices->tonesOf(voiceId);
    QStringList out;
    for (const drift::ScriptPart &part : drift::splitByTone(script)) {
        if (part.sample.isEmpty() || have.contains(part.sample))
            continue;
        const QString label = tr(drift::speechTones()[size_t(drift::speechToneIndex(part.sample))].label);
        if (!out.contains(label))
            out << label;
    }
    return out;
}

bool TtsController::hasSuggestions(const QString &script) const
{
    return keepSuggestions(script) != drift::buildToned(drift::parseToned(script));
}

QString TtsController::keepSuggestions(const QString &script) const
{
    return drift::keepToneSuggestions(script);
}

QString TtsController::dropSuggestions(const QString &script) const
{
    return drift::dropToneSuggestions(script);
}

void TtsController::setSuggesting(bool on)
{
    if (m_suggesting == on)
        return;
    m_suggesting = on;
    emit suggestingChanged();
}

void TtsController::cancelSuggestion()
{
    ++m_suggestGeneration;
    if (m_suggestReply)
        m_suggestReply->abort();
    setSuggesting(false);
}

void TtsController::suggestTones(const QString &script, const QString &voiceId, const QString &lang)
{
    if (m_suggesting)
        return;
    if (!m_localChat.available || !m_localChat.start || !m_localChat.available()) {
        emit suggestionFailed(tr("Tone suggestions need the built-in AI (Qwen). It is free, runs on this "
                                 "computer and needs no account: install it in Extras."));
        return;
    }
    const QString plain = drift::plainSpeechText(script);
    if (plain.trimmed().isEmpty())
        return;
    const QStringList allowed = m_voices->tonesOf(voiceId);
    if (allowed.isEmpty()) {
        emit suggestionFailed(tr("This voice has no tone or style samples yet, so there is nothing to pick "
                                 "from. Add one with the … button next to the voice."));
        return;
    }
    QStringList labels;
    for (const QString &id : allowed) {
        const drift::SpeechTone &tone = drift::speechTones()[size_t(drift::speechToneIndex(id))];
        labels << QStringLiteral("- %1: %2 (%3)").arg(id, QString::fromUtf8(tone.label),
                                                       QString::fromUtf8(tone.hint));
    }
    const QString system = QStringLiteral(
        "You direct a voice actor. You mark how each part of a voice-over script should be read, using "
        "only these labels:\n%1\n\n"
        "Wrap a phrase or sentence in [label]...[/label]. A reading style may contain an emotion inside "
        "it. Leave text unmarked when no label clearly fits; most scripts need only a few marks. Do not "
        "mark single words. Never add, remove, change or reorder any word, number or punctuation, and "
        "keep any [pause ...] as it is. Answer with the marked script only, nothing else.")
                               .arg(labels.join(QLatin1Char('\n')));
    const QString user = QStringLiteral("Language: %1\n\nScript:\n%2").arg(lang, plain);

    setSuggesting(true);
    const int generation = ++m_suggestGeneration;
    const QPointer<TtsController> self(this);
    m_localChat.start([self, generation, script, allowed, system, user, plain](
                          bool ok, const QString &baseUrl, const QString &model, const QString &error) {
        if (!self || generation != self->m_suggestGeneration)
            return;
        if (!ok || baseUrl.isEmpty()) {
            self->setSuggesting(false);
            emit self->suggestionFailed(tr("The built-in AI could not start: %1").arg(error));
            return;
        }
        if (!self->m_nam)
            self->m_nam = new QNetworkAccessManager(self);
        QNetworkRequest request(QUrl(baseUrl + QStringLiteral("/chat/completions")));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setTransferTimeout(180000);
        const QJsonObject body{
            {QStringLiteral("model"), model},
            {QStringLiteral("temperature"), 0.2},
            {QStringLiteral("max_tokens"), int(plain.size()) + 512},
            {QStringLiteral("stream"), false},
            // As AI Assist does with the local server: no thinking, so a small model answers.
            {QStringLiteral("chat_template_kwargs"), QJsonObject{{QStringLiteral("enable_thinking"), false}}},
            {QStringLiteral("messages"),
             QJsonArray{QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), system}},
                        QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), user}}}},
        };
        QNetworkReply *reply = self->m_nam->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        self->m_suggestReply = reply;
        QObject::connect(reply, &QNetworkReply::finished, self, [self, reply, generation, script, allowed] {
            reply->deleteLater();
            if (!self || generation != self->m_suggestGeneration)
                return;
            const QString networkError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
            self->finishSuggestion(script, allowed, reply->readAll(), networkError);
        });
    });
}

void TtsController::finishSuggestion(const QString &script, const QStringList &allowed, const QByteArray &body,
                                     const QString &networkError)
{
    setSuggesting(false);
    if (!networkError.isEmpty()) {
        emit suggestionFailed(tr("The built-in AI did not answer: %1").arg(networkError));
        return;
    }
    const QJsonArray choices = QJsonDocument::fromJson(body).object().value(QStringLiteral("choices")).toArray();
    QString answer = choices.isEmpty() ? QString()
                                       : choices.first().toObject().value(QStringLiteral("message")).toObject()
                                             .value(QStringLiteral("content")).toString();
    static const QRegularExpression think(QStringLiteral("<think>[\\s\\S]*?</think>"));
    static const QRegularExpression fence(QStringLiteral("^\\s*```[A-Za-z]*\\s*\\n|\\n?\\s*```\\s*$"));
    answer.remove(think);
    answer.remove(fence);
    QString merged;
    int changed = 0;
    if (answer.trimmed().isEmpty() || !drift::mergeToneSuggestion(script, answer, allowed, &merged, &changed)) {
        emit suggestionFailed(tr("The AI changed the words of the script, so its suggestion was not used. "
                                 "Try again, or colour the script by hand."));
        return;
    }
    if (changed == 0) {
        emit suggestionFailed(tr("The AI would read it as it is: nothing to add."));
        return;
    }
    emit toneSuggestion(merged, changed);
}

#include "moc_TtsController.cpp"
