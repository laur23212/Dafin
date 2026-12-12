#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

namespace dafin::speech {

class MossServer;

// Dafin: one voice engine behind TtsController. Chatterbox, Supertonic 3 and MOSS-TTS v1.5 each
// implement it; the Speech tab offers every installed engine's languages, and when two engines
// speak the chosen language the user picks which one reads it.
struct EngineVoice
{
    QString id;   // the engine's own name for it ("F1")
    QString name; // shown ("Female 1")
};

struct SpeakRequest
{
    QString text; // plain text: marks already resolved by SpeechScript
    QString lang; // ISO 639-1
    // The voice: one of presetVoices(), or a recording to copy when canCopyVoices().
    QString presetVoice;
    std::vector<float> reference; // mono
    int referenceRate = 0;
    QString referenceText;        // what the recording says, when known
    double pace = 1.0;            // 1 = the engine's normal speed
    double expressiveness = 0.5;  // 0..1, where the engine has such a control
    double temperature = 0.0;     // 0 = the engine's default
    quint32 seed = 0;             // a take's seed
};

struct SpeakResult
{
    std::vector<float> pcm; // mono
    int sampleRate = 0;
    QString notice;         // something the user should know (characters it could not read)
};

class TtsEngine
{
public:
    virtual ~TtsEngine() = default;

    virtual QString id() const = 0;       // "chatterbox", "supertonic", "moss"
    virtual QString name() const = 0;     // shown in the engine picker
    virtual QString addonId() const = 0;  // the Extras entry that installs it
    virtual bool isInstalled() const = 0;
    virtual QStringList languages() const = 0;
    virtual QList<EngineVoice> presetVoices() const = 0;
    // Copies a voice from a recording (the voice library's own voices).
    virtual bool canCopyVoices() const = 0;
    // Takes a tone sample (a recording of the same voice in that mood) for a coloured stretch.
    // An engine that cannot gets the colouring bar greyed out, with the reason.
    virtual bool canUseToneSamples() const = 0;
    // Why tones do not apply, for the greyed-out bar. Empty when they do.
    virtual QString toneLimitation() const { return {}; }

    // Blocking; run on a worker thread. progress(0..1) returning false cancels (empty pcm, *err
    // untouched).
    virtual SpeakResult speak(const SpeakRequest &request, const std::function<bool(double)> &progress,
                              QString *err) = 0;
    // Lets go of the model (or stops its server) to give the memory back.
    virtual void release() {}
};

std::unique_ptr<TtsEngine> makeSupertonicEngine();
std::unique_ptr<TtsEngine> makeMossEngine(MossServer *server);

// The languages of every installed engine, sorted, without repeats.
QStringList installedLanguages(const QList<TtsEngine *> &engines);
// The installed engines that speak `lang`, in the order given (the caller's preference).
QList<TtsEngine *> enginesFor(const QList<TtsEngine *> &engines, const QString &lang);
// The engine to use for `lang`: `chosen` (an engine id the user picked) when it is installed and
// speaks it, else the first that does; nullptr when none does.
TtsEngine *pickEngine(const QList<TtsEngine *> &engines, const QString &lang, const QString &chosen);

} // namespace dafin::speech
