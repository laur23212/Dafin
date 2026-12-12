#include "app/jobs/audio/TtsEngine.h"

#include "app/jobs/audio/MossTts.h"
#include "app/jobs/audio/VoiceLibrary.h"
#include "engine/audio/dsp/FfmpegAudioFilter.h"
#include "engine/ml/runtime/OrtRuntime.h"
#include "engine/ml/speech/SpeechAudio.h"
#include "engine/ml/speech/tts/ChatterboxTts.h"
#include "engine/ml/speech/tts/SupertonicTts.h"

#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>

namespace dafin::speech {

namespace {

// Between sentences an engine read separately, as Chatterbox does.
constexpr int kJoinGapMs = 120;

bool applyPace(std::vector<float> &pcm, int rate, double pace, QString *err)
{
    if (std::abs(pace - 1.0) <= 0.001 || pcm.empty())
        return true;
    drift::FfmpegAudioFilter tempo;
    std::vector<float> paced;
    if (!tempo.open(rate, 1, QStringLiteral("atempo=%1").arg(std::clamp(pace, 0.5, 2.0), 0, 'f', 3), err)
        || !tempo.push(pcm.data(), int(pcm.size()), paced, err) || !tempo.finish(paced, err))
        return false;
    pcm = std::move(paced);
    return true;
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

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress, QString *err) override
    {
        SpeakResult out;
        out.sampleRate = drift::ChatterboxTts::kSampleRate;
        if (!m_ensureLoaded(err))
            return out;
        const auto voice = m_conditioning(r.voiceId, r.tone, err);
        if (!voice)
            return out;
        out.pcm = m_engine->synthesize(r.text, r.lang, *voice, float(r.expressiveness), progress, err, r.delivery);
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
    QList<EngineVoice> presetVoices() const override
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
                o.gapSeconds = kJoinGapMs / 1000.0;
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

std::vector<float> speakWithPauses(const SpeakRequest &request, int sampleRate, bool nativePace,
                                   const std::function<std::vector<float>(const QString &, double, double,
                                                                          QString *)> &one,
                                   QString *err)
{
    const QList<drift::SpeechSegment> segments = drift::splitAtPauses(request.text, request.delivery.linePauseMs);
    int spoken = 0;
    for (const auto &s : segments)
        spoken += s.text.isEmpty() ? 0 : 1;
    if (spoken == 0) {
        if (err && err->isEmpty())
            *err = QStringLiteral("There is nothing to say in this script.");
        return {};
    }
    std::vector<float> out;
    const double span = 1.0 / spoken;
    int done = 0;
    size_t gap = 0;
    for (const drift::SpeechSegment &segment : segments) {
        if (!segment.text.isEmpty()) {
            std::vector<float> pcm = one(segment.text, done * span, span, err);
            if (pcm.empty())
                return {};
            if (!nativePace && !applyPace(pcm, sampleRate, request.delivery.pace, err))
                return {};
            out.insert(out.end(), gap, 0.0f);
            out.insert(out.end(), pcm.begin(), pcm.end());
            gap = size_t(kJoinGapMs) * size_t(sampleRate) / 1000;
            ++done;
        }
        if (segment.pauseAfterMs > 0) {
            // A written pause replaces the short joining gap.
            out.insert(out.end(), size_t(segment.pauseAfterMs) * size_t(sampleRate) / 1000, 0.0f);
            gap = 0;
        }
    }
    return out;
}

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

QStringList installedLanguages(const QList<TtsEngine *> &engines)
{
    QStringList out;
    for (const TtsEngine *e : engines)
        if (e && e->isInstalled())
            out += e->languages();
    out.removeDuplicates();
    out.sort();
    return out;
}

QList<TtsEngine *> enginesFor(const QList<TtsEngine *> &engines, const QString &lang)
{
    QList<TtsEngine *> out;
    for (TtsEngine *e : engines)
        if (e && e->isInstalled() && e->languages().contains(lang))
            out.append(e);
    return out;
}

TtsEngine *pickEngine(const QList<TtsEngine *> &engines, const QString &lang, const QString &chosen)
{
    const QList<TtsEngine *> able = enginesFor(engines, lang);
    for (TtsEngine *e : able)
        if (e->id() == chosen)
            return e;
    return able.value(0);
}

} // namespace dafin::speech
