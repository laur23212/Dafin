#include "app/jobs/audio/TtsEngine.h"

#include "app/jobs/audio/MossTts.h"
#include "app/jobs/audio/VoiceLibrary.h"
#include "engine/ml/runtime/OrtRuntime.h"
#include "engine/ml/speech/SpeechAudio.h"
#include "engine/ml/speech/tts/ChatterboxTts.h"
#include "engine/ml/speech/tts/SupertonicTts.h"

#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>

// Dafin: the voice engines behind TtsController (TtsEngine.h) that run in Dafin or its speech
// server: Chatterbox, Supertonic 3 and MOSS-TTS v1.5. Kitten and Audio8 are in AudioCppTts.cpp.
namespace dafin::speech {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("TtsEngine", text);
}

// ---- Chatterbox ------------------------------------------------------------------------------

class ChatterboxEngine final : public TtsEngine
{
public:
    ChatterboxEngine(drift::ChatterboxTts *engine, std::function<bool(QString *)> ensureLoaded,
                     ConditioningFor conditioning)
        : m_engine(engine)
        , m_ensureLoaded(std::move(ensureLoaded))
        , m_conditioning(std::move(conditioning))
    {
    }

    QString id() const override { return QStringLiteral("chatterbox"); }
    QString name() const override { return QStringLiteral("Chatterbox"); }
    QString blurb() const override
    {
        return QCoreApplication::translate("TtsEngine", "Copies any voice from a short recording, with tone samples. 23 languages, not Romanian.");
    }
    QStringList addonIds() const override { return {QStringLiteral("tts.chatterbox-multilingual")}; }
    bool isInstalled() const override
    {
        return !drift::resolveChatterboxModelDir().isEmpty() && drift::ort::available();
    }
    QStringList languages() const override { return drift::ChatterboxTts::supportedLanguages(); }
    bool canCopyVoices() const override { return true; }
    bool canUseToneSamples() const override { return true; }
    bool usesExpressiveness() const override { return true; }

    QList<EngineOption> options(const QString &) const override
    {
        return {numberOption(QStringLiteral("cfg"), tr("CFG / Pace"), 0.0, 0.0, 1.0, 0.05,
                             tr("Chatterbox's own app starts at 0.5: lower is slower and more deliberate. "
                                "0 is off and fastest; above 0, speech takes about twice as long to make.")),
                numberOption(QStringLiteral("temperature"), tr("Temperature"), 0.8, 0.05, 5.0, 0.05,
                             tr("Higher varies the reading more.")),
                numberOption(QStringLiteral("min_p"), tr("Min P"), 0.05, 0.0, 1.0, 0.01),
                numberOption(QStringLiteral("top_p"), tr("Top P"), 1.0, 0.05, 1.0, 0.05, tr("1 turns it off.")),
                numberOption(QStringLiteral("repetition_penalty"), tr("Repetition penalty"), 1.2, 1.0, 2.0, 0.05),
                intOption(QStringLiteral("seed"), tr("Seed"), 0, 0, 999999999,
                          tr("0: the first take is the steady reading, later ones differ. Any other number "
                             "repeats the same reading."))};
    }

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress, QString *err) override
    {
        SpeakResult out;
        out.sampleRate = drift::ChatterboxTts::kSampleRate;
        if (!m_ensureLoaded(err))
            return out;
        const auto voice = m_conditioning(r.voiceId, r.tone, err);
        if (!voice)
            return out;
        const QVariantMap o = r.options.isEmpty() ? optionValues(options({}), {}) : r.options;
        drift::SpeechOptions delivery = r.delivery;
        delivery.cfgWeight = o.value(QStringLiteral("cfg")).toDouble();
        delivery.temperature = o.value(QStringLiteral("temperature")).toDouble();
        delivery.minP = o.value(QStringLiteral("min_p")).toDouble();
        delivery.topP = o.value(QStringLiteral("top_p")).toDouble();
        delivery.repetitionPenalty = o.value(QStringLiteral("repetition_penalty")).toDouble();
        if (const quint32 seed = o.value(QStringLiteral("seed")).toUInt(); seed > 0)
            delivery.seed = seed;
        // The steady reading (seed 0) takes the likeliest sound every time, which would ignore the
        // sampling settings: once they are changed, read with a fixed seed instead.
        else if (delivery.seed == 0
                 && (std::abs(delivery.temperature - 0.8) > 1e-6 || std::abs(delivery.minP - 0.05) > 1e-6
                     || delivery.topP < 1.0))
            delivery.seed = 1;
        out.pcm = m_engine->synthesize(r.text, r.lang, *voice, float(r.expressiveness), progress, err, delivery);
        return out;
    }

private:
    drift::ChatterboxTts *m_engine;
    std::function<bool(QString *)> m_ensureLoaded;
    ConditioningFor m_conditioning;
};

// ---- Supertonic 3 ----------------------------------------------------------------------------

class SupertonicEngine final : public TtsEngine
{
public:
    QString id() const override { return QStringLiteral("supertonic"); }
    QString name() const override { return QStringLiteral("Supertonic 3"); }
    QString blurb() const override
    {
        return QCoreApplication::translate("TtsEngine", "Small and fast, on the processor. Ten preset voices, no voice copying. It has no letter ă and "
                  "reads it as a.");
    }
    QStringList addonIds() const override { return {QStringLiteral("dafin.tts.supertonic3")}; }
    bool isInstalled() const override
    {
        return !drift::resolveSupertonicModelDir().isEmpty() && drift::ort::available();
    }
    QStringList languages() const override { return drift::SupertonicTts::supportedLanguages(); }
    QList<ScriptTag> scriptTags() const override
    {
        return {{tr("laugh"), QStringLiteral("<laugh>")},
                {tr("breath"), QStringLiteral("<breath>")},
                {tr("sigh"), QStringLiteral("<sigh>")}};
    }
    QList<EngineOption> options(const QString &) const override
    {
        return {intOption(QStringLiteral("steps"), tr("Quality steps"), 8, 2, 32,
                          tr("More steps sound cleaner and take longer.")),
                numberOption(QStringLiteral("silence"), tr("Silence between sentences (s)"),
                             kJoinGapMs / 1000.0, 0.0, 1.5, 0.02),
                intOption(QStringLiteral("seed"), tr("Seed"), 0, 0, 999999999,
                          tr("0: each new take differs. Any other number repeats the same reading."))};
    }

    QList<EngineVoice> presetVoices(const QString &) const override
    {
        QMutexLocker lock(&m_mutex);
        QList<EngineVoice> out;
        for (const auto &v : m_tts->voices())
            out.append({v.id, v.name});
        return out;
    }
    bool canCopyVoices() const override { return false; }
    bool canUseToneSamples() const override { return false; }
    QString toneLimitation() const override
    {
        return QCoreApplication::translate("TtsEngine", "Supertonic reads with its own preset voices and cannot copy a recording, so tone samples do "
                  "not apply to it. Choose Chatterbox or MOSS for coloured lines.");
    }

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress, QString *err) override
    {
        QMutexLocker lock(&m_mutex);
        SpeakResult out;
        out.sampleRate = drift::SupertonicTts::kSampleRate;
        QString voice = r.voiceId;
        const auto voices = m_tts->voices();
        if (std::none_of(voices.begin(), voices.end(), [&](const auto &v) { return v.id == voice; }))
            voice = voices.isEmpty() ? QString() : voices.first().id;
        QString unread;
        out.pcm = speakWithPauses(
            r, out.sampleRate, true,
            [&](const QString &text, double from, double span, QString *e) {
                drift::SupertonicTts::Options o;
                o.speed = float(1.05 * std::clamp(r.delivery.pace, 0.5, 2.0));
                o.seed = r.delivery.seed;
                if (const quint32 fixed = r.options.value(QStringLiteral("seed")).toUInt(); fixed > 0)
                    o.seed = fixed;
                o.steps = r.options.value(QStringLiteral("steps"), 8).toInt();
                o.gapSeconds = r.options.value(QStringLiteral("silence"), kJoinGapMs / 1000.0).toDouble();
                auto pcm = m_tts->synthesize(text, r.lang, voice, o,
                                             [&](double p) { return !progress || progress(from + span * p); }, e);
                unread += m_tts->unreadCharacters();
                return pcm;
            },
            err);
        if (!unread.isEmpty()) {
            // The breve is the common case in Romanian: say what it means for the words.
            out.notice = unread.contains(QChar(0x0306))
                ? QCoreApplication::translate("TtsEngine", "Supertonic has no letter ă: it reads ă as a (casă sounds like casa). Use MOSS where that "
                     "matters.")
                : QCoreApplication::translate("TtsEngine", "Supertonic has no sound for these characters and skipped them: %1").arg(unread);
        }
        return out;
    }

    void release() override
    {
        QMutexLocker lock(&m_mutex);
        m_tts = std::make_unique<drift::SupertonicTts>(); // sessions and voices freed
    }

private:
    mutable QMutex m_mutex;
    std::unique_ptr<drift::SupertonicTts> m_tts = std::make_unique<drift::SupertonicTts>();
};

// ---- MOSS-TTS v1.5 ---------------------------------------------------------------------------

class MossEngine final : public TtsEngine
{
public:
    explicit MossEngine(MossServer *server)
        : m_server(server)
        , m_tts(server)
    {
    }

    QString id() const override { return QStringLiteral("moss"); }
    QString name() const override { return QStringLiteral("MOSS-TTS v1.5"); }
    QString blurb() const override
    {
        return QCoreApplication::translate("TtsEngine", "Copies any voice from a short recording, with tone samples, and reads ă properly. Large: it "
                  "needs a graphics card.");
    }
    QStringList addonIds() const override
    {
        return {QStringLiteral("dafin.tts.moss15.local"), QStringLiteral("dafin.moss-tts-server.vulkan")};
    }
    bool isInstalled() const override { return MossTts::isInstalled(); }
    QStringList languages() const override { return MossTts::supportedLanguages(); }
    bool canCopyVoices() const override { return true; }
    bool canUseToneSamples() const override { return true; }

    QList<EngineOption> options(const QString &) const override
    {
        EngineOption words = textOption(QStringLiteral("reference_text"), tr("Words in the voice recording"),
                                        tr("Optional: with the exact words, the copy is closer."));
        words.perVoice = true;
        return {words,
                numberOption(QStringLiteral("audio_temperature"), tr("Sound temperature"), 1.7, 0.05, 3.0, 0.05,
                             tr("Higher varies the reading more.")),
                numberOption(QStringLiteral("audio_top_p"), tr("Sound Top P"), 0.8, 0.05, 1.0, 0.05),
                intOption(QStringLiteral("audio_top_k"), tr("Sound Top K"), 25, 1, 200),
                numberOption(QStringLiteral("audio_repetition_penalty"), tr("Repetition penalty"), 1.0, 1.0, 2.0, 0.05),
                numberOption(QStringLiteral("text_temperature"), tr("Text temperature"), 1.5, 0.05, 3.0, 0.05),
                numberOption(QStringLiteral("text_top_p"), tr("Text Top P"), 1.0, 0.05, 1.0, 0.05),
                intOption(QStringLiteral("text_top_k"), tr("Text Top K"), 50, 1, 200),
                intOption(QStringLiteral("seed"), tr("Seed"), 0, 0, 999999999,
                          tr("0: each new take differs. Any other number repeats the same reading.")),
                numberOption(QStringLiteral("seconds"), tr("Length to aim for, per piece (s)"), 0.0, 0.0, 120.0, 0.5,
                             tr("0: the model decides.")),
                intOption(QStringLiteral("max_new_tokens"), tr("Longest piece (tokens)"), 4096, 256, 8192)};
    }

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress, QString *err) override
    {
        SpeakResult out;
        out.sampleRate = MossTts::kSampleRate;
        MossTts::Options o;
        const QString recording = VoiceLibrary::recordingFor(r.voiceId, r.tone);
        if (!recording.isEmpty()) {
            // At the model's own rate, so the server does not resample it linearly; at most 20 s.
            o.reference = drift::readMono(recording, 0, 20 * drift::kUsPerSecond, MossTts::kSampleRate);
            o.referenceRate = MossTts::kSampleRate;
        }
        // A take's seed; the first take (0) lets the server pick.
        o.seed = r.delivery.seed == 0 ? -1 : qint64(r.delivery.seed);
        if (const qint64 fixed = r.options.value(QStringLiteral("seed")).toLongLong(); fixed > 0)
            o.seed = fixed;
        // Only what the user changed is sent, so the server keeps its own defaults for the rest.
        for (const EngineOption &option : options({})) {
            const QVariant v = r.options.value(option.id);
            if (option.id.startsWith(QLatin1String("audio_")) || option.id.startsWith(QLatin1String("text_"))) {
                if (v.isValid() && v != option.value)
                    o.sampling.insert(option.id, QJsonValue::fromVariant(v));
            }
        }
        o.referenceText = r.tone.isEmpty() ? r.options.value(QStringLiteral("reference_text")).toString() : QString();
        o.tokenCount = int(std::lround(r.options.value(QStringLiteral("seconds")).toDouble() * 12.5));
        if (const int tokens = r.options.value(QStringLiteral("max_new_tokens")).toInt(); tokens != 4096)
            o.maxNewTokens = tokens;
        out.pcm = speakWithPauses(
            r, out.sampleRate, false,
            [&](const QString &text, double from, double span, QString *e) {
                int rate = 0;
                auto pcm = m_tts.synthesize(text, r.lang, o,
                                            [&](double p) { return !progress || progress(from + span * p); },
                                            &rate, e);
                if (!pcm.empty() && rate != MossTts::kSampleRate) {
                    if (e)
                        *e = QCoreApplication::translate("TtsEngine", "MOSS answered at %1 Hz instead of %2 Hz.").arg(rate).arg(MossTts::kSampleRate);
                    return std::vector<float>{};
                }
                return pcm;
            },
            err);
        return out;
    }

    void release() override
    {
        if (m_server)
            QMetaObject::invokeMethod(m_server, &MossServer::stop, Qt::QueuedConnection);
    }

private:
    MossServer *m_server = nullptr;
    MossTts m_tts;
};

} // namespace

std::unique_ptr<TtsEngine> makeChatterboxEngine(drift::ChatterboxTts *engine,
                                                std::function<bool(QString *)> ensureLoaded,
                                                ConditioningFor conditioning)
{
    return std::make_unique<ChatterboxEngine>(engine, std::move(ensureLoaded), std::move(conditioning));
}

std::unique_ptr<TtsEngine> makeSupertonicEngine()
{
    return std::make_unique<SupertonicEngine>();
}

std::unique_ptr<TtsEngine> makeMossEngine(MossServer *server)
{
    return std::make_unique<MossEngine>(server);
}

} // namespace dafin::speech
