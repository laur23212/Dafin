#pragma once

#include "engine/ml/speech/tts/SpeechScript.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <vector>

#include <optional>

namespace drift {
class ChatterboxTts;
struct VoiceConditioning;
}

namespace dafin::speech {

class MossServer;

// Dafin: one voice engine behind TtsController. Chatterbox, Supertonic 3 and MOSS-TTS v1.5 each
// implement it; the Speech tab offers every installed engine's languages, and when two engines
// speak the chosen language the user picks which one reads it (remembered per language).
struct EngineVoice
{
    QString id;   // a voice library id, or the engine's own preset ("F1")
    QString name; // shown ("Female 1")
};

// One stretch of script, already cut by tone and with pronunciations applied. Pauses
// ([pause 1.5s], line breaks) are still in the text; every engine honours them.
struct SpeakRequest
{
    QString text;
    QString lang;     // ISO 639
    QString voiceId;  // voice library id (engines that copy voices) or a preset id
    QString tone;     // tone/style sample id, empty for the voice's own recording; only passed
                      // when the engine canUseToneSamples() and the voice has that sample
    drift::SpeechOptions delivery; // pace, pause at new lines, take seed
    double expressiveness = 0.5;   // 0..1, where the engine has such a control
    QVariantMap options;           // the engine's own settings (optionValues), by option id
};

// One setting an engine offers beyond pace and pauses. The panels draw a control for each, and
// TtsController remembers what the user chose.
struct EngineOption
{
    enum class Type { Number, Integer, Toggle, Choice, Text };
    QString id;
    QString label;
    QString hint;
    Type type = Type::Number;
    QVariant value;           // the default
    double min = 0.0;
    double max = 1.0;
    double step = 0.05;
    QStringList choices;      // Choice: the values
    QStringList choiceLabels; // Choice: what is shown, same length
    bool perVoice = false;    // remembered for each voice (what a recording says)
};

EngineOption numberOption(const QString &id, const QString &label, double value, double min, double max,
                          double step, const QString &hint = {});
EngineOption intOption(const QString &id, const QString &label, int value, int min, int max,
                       const QString &hint = {});
EngineOption toggleOption(const QString &id, const QString &label, bool value, const QString &hint = {});
EngineOption choiceOption(const QString &id, const QString &label, const QStringList &values,
                          const QStringList &labels, const QString &value, const QString &hint = {});
EngineOption textOption(const QString &id, const QString &label, const QString &hint = {});

// `stored` made valid for `option`: clamped to its range, one of its choices; the default when it
// is missing or nonsense.
QVariant optionValue(const EngineOption &option, const QVariant &stored);
// Every option's valid value, keyed by id.
QVariantMap optionValues(const QList<EngineOption> &options, const QVariantMap &stored);

// Markup an engine reads in the script (a laugh, an emotion), offered as buttons to insert.
struct ScriptTag
{
    QString label;
    QString text;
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
    virtual QString blurb() const = 0;    // one line: what it is good at, shown under the picker
    virtual QStringList addonIds() const = 0; // the Extras entries that install it
    virtual bool isInstalled() const = 0;
    virtual QStringList languages() const = 0;
    // Its own fixed voices for `lang` (empty: all). Empty for engines that read only with the
    // voice library's voices.
    virtual QList<EngineVoice> presetVoices(const QString &lang = {}) const
    {
        Q_UNUSED(lang)
        return {};
    }
    // Its own settings for `lang`, in the order shown.
    virtual QList<EngineOption> options(const QString &lang = {}) const
    {
        Q_UNUSED(lang)
        return {};
    }
    virtual bool usesExpressiveness() const { return false; }
    virtual QList<ScriptTag> scriptTags() const { return {}; }
    // Performs a coloured stretch's mood itself, without a tone sample.
    virtual bool actsTone(const QString &tone) const
    {
        Q_UNUSED(tone)
        return false;
    }
    // Copies a voice from a recording (the voice library's own voices).
    virtual bool canCopyVoices() const = 0;
    // Takes a tone sample (a recording of the same voice in that mood) for a coloured stretch.
    virtual bool canUseToneSamples() const = 0;
    // Why tones do not apply, for the greyed-out colouring bar. Empty when they do.
    virtual QString toneLimitation() const { return {}; }

    // Blocking; run on the model lane. progress(0..1) returning false cancels (empty pcm, *err
    // untouched). On failure: empty pcm, *err set.
    virtual SpeakResult speak(const SpeakRequest &request, const std::function<bool(double)> &progress,
                              QString *err) = 0;
    // Lets go of the model (or stops its server) to give the memory back.
    virtual void release() {}
};

// A voice's (or tone sample's) Chatterbox conditioning: VoiceLibrary::conditioning.
using ConditioningFor = std::function<std::optional<drift::VoiceConditioning>(
    const QString &voiceId, const QString &tone, QString *err)>;

// Chatterbox: the voice library's conditioning (cached encoder output) and the shared engine,
// loaded through `ensureLoaded` so TtsController's loading state stays right.
std::unique_ptr<TtsEngine> makeChatterboxEngine(drift::ChatterboxTts *engine,
                                                std::function<bool(QString *)> ensureLoaded,
                                                ConditioningFor conditioning);
std::unique_ptr<TtsEngine> makeSupertonicEngine();
std::unique_ptr<TtsEngine> makeMossEngine(MossServer *server);
// Kitten TTS (three models) and Audio8-TTS, on audio.cpp's command line (AudioCppTts.cpp).
std::unique_ptr<TtsEngine> makeKittenMiniEngine();
std::unique_ptr<TtsEngine> makeKittenTts2MiniEngine();
std::unique_ptr<TtsEngine> makeKittenTts2Engine();
std::unique_ptr<TtsEngine> makeAudio8Engine();

// The languages of every installed engine, sorted, without repeats.
QStringList installedLanguages(const QList<TtsEngine *> &engines);
// The installed engines that speak `lang`, in the order given (the caller's preference).
QList<TtsEngine *> enginesFor(const QList<TtsEngine *> &engines, const QString &lang);
// The engine to use for `lang`: `chosen` (an engine id the user picked) when it is installed and
// speaks it, else the first that does; nullptr when none does.
TtsEngine *pickEngine(const QList<TtsEngine *> &engines, const QString &lang, const QString &chosen);

// Silence between sentences an engine read separately, as Chatterbox leaves.
constexpr int kJoinGapMs = 120;

// Speaks text with pauses for an engine that only reads plain sentences: the script is cut at its
// [pause] marks and line breaks, `one` reads each piece, silence goes between, and when
// `nativePace` is false the pace is applied afterwards with FFmpeg's atempo (pitch kept).
std::vector<float> speakWithPauses(const SpeakRequest &request, int sampleRate, bool nativePace,
                                   const std::function<std::vector<float>(const QString &text, double from,
                                                                          double span, QString *err)> &one,
                                   QString *err);

} // namespace dafin::speech
