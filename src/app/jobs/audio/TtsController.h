#pragma once

#include "app/jobs/audio/TtsEngine.h"
#include "engine/ml/speech/tts/ChatterboxTts.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <functional>
#include <memory>

class AppController;
class QNetworkAccessManager;
class QNetworkReply;
class JobContext;
class VoiceLibrary;

namespace dafin::speech {
class MossServer;
}

// Local text-to-speech, reached from QML as EditorState.tts. Dafin: several voice engines sit behind
// it (TtsEngine.h): Chatterbox, Supertonic 3 and MOSS-TTS v1.5, each an Extras download. The
// languages offered are every installed engine's; a script is read by the engine chosen for its
// language (remembered per language, the first installed one otherwise). Chatterbox is loaded once
// on first use (warmUp() starts that early) and kept. Every job that touches an engine runs on
// JobRegistry's single model lane, which is what keeps two of them from using one at once.
class TtsController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool modelLoaded READ modelLoaded NOTIFY loadStateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadStateChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString lastVoice READ lastVoice NOTIFY lastUsedChanged)
    Q_PROPERTY(QString lastLanguage READ lastLanguage NOTIFY lastUsedChanged)
    Q_PROPERTY(double lastExaggeration READ lastExaggeration NOTIFY lastUsedChanged)
    Q_PROPERTY(double lastPace READ lastPace NOTIFY lastUsedChanged)
    Q_PROPERTY(int lastLinePauseMs READ lastLinePauseMs NOTIFY lastUsedChanged)
    Q_PROPERTY(QString pronunciations READ pronunciations WRITE setPronunciations NOTIFY pronunciationsChanged)
    // Takes made from the current settings, oldest first, as file: URLs.
    Q_PROPERTY(QStringList takes READ takes NOTIFY takesChanged)
    // The built-in AI is reading the script to suggest tones.
    Q_PROPERTY(bool suggesting READ suggesting NOTIFY suggestingChanged)
    // Bumped when an engine is installed or removed, or the engine chosen for a language changes.
    Q_PROPERTY(int engineRevision READ engineRevision NOTIFY enginesChanged)
    // Move when an engine setting changes, and when the voice library's voices do.
    Q_PROPERTY(int optionsRevision READ optionsRevision NOTIFY optionsChanged)
    Q_PROPERTY(int voiceRevision READ voiceRevision NOTIFY voiceListChanged)

public:
    static constexpr int kMaxTakes = 5;

    // How the built-in AI (local Qwen, LocalLlm) is reached, set by main.cpp: whether one is
    // installed, and starting it, which answers with its OpenAI-style address and model name.
    using LocalChatReady = std::function<void(bool ok, const QString &baseUrl, const QString &model,
                                              const QString &error)>;
    struct LocalChat
    {
        std::function<bool()> available;
        std::function<void(LocalChatReady)> start;
    };

    TtsController(AppController *app, QObject *parent = nullptr);
    ~TtsController() override;

    void setVoices(VoiceLibrary *voices);

    bool available() const { return m_available; }
    bool modelLoaded() const { return m_loaded.load(); }
    bool loading() const { return m_loading.load(); }
    bool running() const { return m_running; }
    double progress() const { return m_progress; }
    QString status() const { return m_status; }
    QString lastVoice() const;
    QString lastLanguage() const;
    double lastExaggeration() const;
    double lastPace() const;
    int lastLinePauseMs() const;
    QString pronunciations() const;
    void setPronunciations(const QString &rules);
    QStringList takes() const;
    bool suggesting() const { return m_suggesting; }
    void setLocalChat(LocalChat chat) { m_localChat = std::move(chat); }
    // The graphics card's memory in GB (LocalLlm's probe), for how MOSS is started.
    void setGraphicsMemory(std::function<double()> vramGb);

    // [{id, label, family, color, style, hint}]: the tones and reading styles a script can mark.
    Q_INVOKABLE QVariantList toneCatalog() const;
    // The script's words without marks.
    Q_INVOKABLE QString plainText(const QString &script) const;
    // Labels of the marks in `script` this voice has no sample for (they would be read plainly).
    Q_INVOKABLE QStringList missingTones(const QString &script, const QString &voiceId) const;
    // Asks the built-in AI to mark what the user left unmarked, using only the tones and styles this
    // voice has samples for. Answers with toneSuggestion (the script with [~id] marks) or
    // suggestionFailed. The user's own marks are never changed.
    Q_INVOKABLE void suggestTones(const QString &script, const QString &voiceId, const QString &lang);
    Q_INVOKABLE void cancelSuggestion();
    Q_INVOKABLE bool hasSuggestions(const QString &script) const;
    Q_INVOKABLE QString keepSuggestions(const QString &script) const;
    Q_INVOKABLE QString dropSuggestions(const QString &script) const;

    // [{code, label}] for the languages the installed engines speak.
    Q_INVOKABLE QVariantList languageOptions() const;
    int engineRevision() const { return m_engineRevision; }
    // Every engine Dafin knows, installed or not: [{id, name, blurb, installed, languages,
    // canCopyVoices, canUseToneSamples, toneLimitation, presets: [{id, name}], addonIds}].
    Q_INVOKABLE QVariantList engines() const;
    // The installed engines that speak `lang`, in the same form; the user picks when there are two.
    Q_INVOKABLE QVariantList enginesFor(const QString &lang) const;
    // The engine that will read `lang` (the user's choice, else the first installed); {} when none.
    Q_INVOKABLE QVariantMap engineFor(const QString &lang) const;
    Q_INVOKABLE void setEngineFor(const QString &lang, const QString &engineId);
    // True when a language Chatterbox lacks (Romanian) would come with an engine not installed yet.
    Q_INVOKABLE bool moreLanguagesAvailable() const;
    // Short AI-generated clips of an engine's voices, to hear before downloading it
    // (speech-samples/samples.json): [{voice, name, lang, text, url, referenceUrl}]. Only clips
    // whose file exists.
    Q_INVOKABLE QVariantList voiceSamples(const QString &engineId) const;
    // The settings of the engine that reads `lang`: [{id, label, hint, type: "number" | "int" |
    // "toggle" | "choice" | "text", value, def, min, max, step, choices: [{value, label}]}].
    Q_INVOKABLE QVariantList engineOptions(const QString &lang, const QString &voiceId) const;
    Q_INVOKABLE void setEngineOption(const QString &lang, const QString &id, const QVariant &value,
                                     const QString &voiceId);
    Q_INVOKABLE void resetEngineOptions(const QString &lang, const QString &voiceId);
    // For an engine with voices of its own that also copies voices: both lists, [{id, name}].
    // For the assistant's tools: every language any engine speaks, installed or not; the engine a
    // preset voice belongs to (empty for a library voice); and what each installed engine offers.
    QStringList spokenLanguages() const;
    QString presetEngine(const QString &voiceId, const QString &lang) const;
    QVariantList engineSummaries(const QString &lang) const;
    Q_INVOKABLE QVariantList voiceChoices(const QString &lang) const;
    int optionsRevision() const { return m_optionsRevision; }
    int voiceRevision() const { return m_voiceRevision; }
    Q_INVOKABLE void warmUp();
    Q_INVOKABLE void cancel();
    // `options` in the calls below: {pace: 0.5..2, linePauseMs}; missing keys use the defaults.
    // Returns the job id, or empty when nothing was started. atSeconds < 0 means the playhead and
    // track < 0 the first audio lane with room.
    Q_INVOKABLE QString generate(const QString &text, const QString &voiceId, const QString &lang,
                                 double exaggeration, bool place = true, double atSeconds = -1.0,
                                 int track = -1, const QVariantMap &options = {});
    // Speaks the text into a file without touching the project or the bin, for listening first.
    // With the same settings as the takes on offer it adds another one, read differently;
    // otherwise it starts over. previewReady carries the new take's file: URL. Returns the job id.
    Q_INVOKABLE QString preview(const QString &text, const QString &voiceId, const QString &lang,
                                double exaggeration, const QVariantMap &options = {});
    // Puts the speech at the playhead on the first audio track with room: take number `take` when
    // the takes were made from exactly these settings (no second synthesis), else a new one.
    // Returns the job id of a new synthesis, or "preview" when a take was placed, or empty.
    Q_INVOKABLE QString insertAtPlayhead(const QString &text, const QString &voiceId,
                                         const QString &lang, double exaggeration,
                                         const QVariantMap &options = {}, int take = -1);
    // The same speech as a file in the media bin only, to drag onto the timeline by hand.
    Q_INVOKABLE QString addToMedia(const QString &text, const QString &voiceId, const QString &lang,
                                   double exaggeration, const QVariantMap &options = {}, int take = -1);
    // Copies take number `take` to `destination` (.flac or .wav). False, with finished(), on failure.
    Q_INVOKABLE bool saveTake(int take, const QUrl &destination);

    // The subtitle clip at (trackIndex, clipIndex): one voiced clip per caption, on new audio tracks.
    // Each caption is read like a script (tone marks, pauses, pronunciation, pace); `options` as
    // above, the defaults when empty.
    Q_INVOKABLE QString voiceoverFromSubtitles(int trackIndex, int clipIndex, const QString &voiceId,
                                               const QString &lang, double exaggeration,
                                               const QVariantMap &options = {});

    // Model-lane workers only: loads on first use, then reuses the session.
    bool ensureLoaded(QString *err);
    drift::ChatterboxTts &engine() { return m_engine; }

public slots:
    void refreshAvailability();

signals:
    void optionsChanged();
    void voiceListChanged();
    void availableChanged();
    void loadStateChanged();
    void runningChanged();
    void progressChanged();
    void statusChanged();
    void lastUsedChanged();
    void finished(bool ok, const QString &message);
    void previewReady(const QString &url);
    void takesChanged();
    void suggestingChanged();
    void enginesChanged();
    void toneSuggestion(const QString &script, int changed);
    void suggestionFailed(const QString &message);
    void pronunciationsChanged();

private:
    struct Take
    {
        QString path;
        quint32 seed = 0;
    };
    // What a job learns besides the audio: marks read plainly, and the engine's own notes.
    struct SpeakNotes
    {
        QStringList missing;
        QStringList notices;
    };
    // Speaks a marked script with the engine chosen for `lang`: each part from its tone's sample,
    // pronunciations applied per part. Marks the voice (or engine) has no sample for are read
    // plainly and listed in notes->missing. Empty on failure (err set) or when cancelled (err
    // empty); *rate is the audio's sample rate.
    std::vector<float> speak(JobContext &ctx, dafin::speech::TtsEngine *engine, const QString &script,
                             const QString &voiceId, const QString &lang, double exaggeration,
                             const drift::SpeechOptions &options, const QString &rules, double base,
                             double span, const QString &status, SpeakNotes *notes, int *rate, QString *err);
    // The model-lane body shared by generate and preview: speaks `script` into `path`.
    void synthesize(JobContext &ctx, dafin::speech::TtsEngine *engine, const QString &script,
                    const QString &voiceId, const QString &lang, double exaggeration,
                    const drift::SpeechOptions &options, const QString &rules,
                    const QString &path, SpeakNotes *notes);
    QList<dafin::speech::TtsEngine *> engineList() const;
    dafin::speech::TtsEngine *engineById(const QString &id) const;
    dafin::speech::TtsEngine *engineForLanguage(const QString &lang) const;
    QVariantMap engineRow(const dafin::speech::TtsEngine *engine, const QString &lang = {}) const;
    // The user's settings for `engine` (every option, defaults where untouched).
    QVariantMap storedOptions(const dafin::speech::TtsEngine *engine, const QString &lang,
                              const QString &voiceId) const;
    QString placeTake(const QString &text, const QString &voiceId, const QString &lang,
                      double exaggeration, const QVariantMap &options, int take, bool place);
    // Says why nothing can be spoken in `lang`, for finished(false, ...).
    QString noEngineMessage(const QString &lang) const;
    void finishSuggestion(const QString &script, const QStringList &allowed, const QByteArray &body,
                          const QString &networkError);
    void setSuggesting(bool on);
    static drift::SpeechOptions speechOptions(const QVariantMap &options);
    QString takeKeyFor(const QString &text, const QString &voiceId, const QString &lang,
                       double exaggeration, const drift::SpeechOptions &options) const;
    static QString notesText(const SpeakNotes &notes);
    QString voiceNameFor(const dafin::speech::TtsEngine *engine, const QString &voiceId) const;
    void dropTakes();
    void remember(const QString &voiceId, const QString &lang, double exaggeration);
    void rememberDelivery(const drift::SpeechOptions &options);
    void pollJob();
    void endJob();
    void setStatus(const QString &status);

    AppController *m_app = nullptr;
    VoiceLibrary *m_voices = nullptr;
    drift::ChatterboxTts m_engine;
    bool m_available = false;
    std::atomic<bool> m_loaded{false};
    std::atomic<bool> m_loading{false};
    bool m_running = false;
    double m_progress = 0.0;
    QString m_status;
    QString m_jobId;
    QString m_loadJobId;
    QTimer m_poll;
    bool m_shownLoaded = false;
    bool m_shownLoading = false;
    // The takes on offer from preview() and the settings they were made with.
    QList<Take> m_takes;
    QString m_takesKey;
    LocalChat m_localChat;
    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_suggestReply;
    bool m_suggesting = false;
    int m_suggestGeneration = 0;
    dafin::speech::MossServer *m_moss = nullptr;
    std::vector<std::unique_ptr<dafin::speech::TtsEngine>> m_engines;
    int m_engineRevision = 0;
    int m_optionsRevision = 0;
    int m_voiceRevision = 0;
};
