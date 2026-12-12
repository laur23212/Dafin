#include "app/jobs/audio/TtsEngine.h"

#include "app/jobs/audio/MossTts.h"
#include "engine/ml/speech/tts/SupertonicTts.h"

#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>

namespace dafin::speech {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("TtsEngine", text);
}

class SupertonicEngine final : public TtsEngine
{
public:
    QString id() const override { return QStringLiteral("supertonic"); }
    QString name() const override { return QStringLiteral("Supertonic 3"); }
    QString addonId() const override { return QStringLiteral("dafin.tts.supertonic3"); }
    bool isInstalled() const override { return !drift::resolveSupertonicModelDir().isEmpty(); }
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
        return tr("Supertonic reads with its own preset voices and cannot copy a recording, so tone "
                  "samples do not apply. Use Chatterbox or MOSS for coloured lines.");
    }

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress,
                      QString *err) override
    {
        QMutexLocker lock(&m_mutex);
        drift::SupertonicTts::Options o;
        o.speed = float(1.05 * std::clamp(r.pace, 0.5, 2.0));
        o.seed = r.seed;
        QString voice = r.presetVoice;
        if (voice.isEmpty()) {
            const auto voices = m_tts->voices();
            voice = voices.isEmpty() ? QString() : voices.first().id;
        }
        SpeakResult out;
        out.pcm = m_tts->synthesize(r.text, r.lang, voice, o, progress, err);
        out.sampleRate = drift::SupertonicTts::kSampleRate;
        if (const QString unread = m_tts->unreadCharacters(); !unread.isEmpty())
            out.notice = tr("Supertonic has no sound for these characters and skipped them: %1").arg(unread);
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
    QString addonId() const override { return QStringLiteral("dafin.tts.moss15.local"); }
    bool isInstalled() const override { return MossTts::isInstalled(); }
    QStringList languages() const override { return MossTts::supportedLanguages(); }
    QList<EngineVoice> presetVoices() const override
    {
        return {{QString(), tr("MOSS's own voice")}};
    }
    bool canCopyVoices() const override { return true; }
    bool canUseToneSamples() const override { return true; }

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress,
                      QString *err) override
    {
        MossTts::Options o;
        o.reference = r.reference;
        o.referenceRate = r.referenceRate;
        o.referenceText = r.referenceText;
        o.temperature = float(r.temperature);
        o.seed = qint64(r.seed);
        SpeakResult out;
        out.pcm = m_tts.synthesize(r.text, r.lang, o, progress, &out.sampleRate, err);
        if (!out.pcm.empty() && std::abs(r.pace - 1.0) > 0.02)
            out.notice = tr("MOSS has no speed control: the pace is applied afterwards.");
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
