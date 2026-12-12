#pragma once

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

// Local Chatterbox text-to-speech, reached from QML as EditorState.tts. Owns the one shared engine:
// loading it takes about a minute, so it is loaded once on first use (warmUp() starts that early)
// and kept. Every job that touches it runs on JobRegistry's single model lane, which is what keeps
// two of them from using the engine at once.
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

    void setVoices(VoiceLibrary *voices) { m_voices = voices; }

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

    // [{code, label}] for the languages the model supports.
    Q_INVOKABLE QVariantList languageOptions() const;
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

    // The subtitle clip at (trackIndex, clipIndex): one voiced clip per caption, on new audio tracks.
    Q_INVOKABLE QString voiceoverFromSubtitles(int trackIndex, int clipIndex, const QString &voiceId,
                                               const QString &lang, double exaggeration);

    // Model-lane workers only: loads on first use, then reuses the session.
    bool ensureLoaded(QString *err);
    drift::ChatterboxTts &engine() { return m_engine; }

public slots:
    void refreshAvailability();

signals:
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
    void toneSuggestion(const QString &script, int changed);
    void suggestionFailed(const QString &message);
    void pronunciationsChanged();

private:
    struct Take
    {
        QString path;
        quint32 seed = 0;
    };
    // Speaks a marked script: each part from its tone's sample, pronunciations applied per part.
    // Marks the voice has no sample for are read plainly and their labels added to `missing`.
    // Empty on failure (err set) or when cancelled (err empty).
    std::vector<float> speak(JobContext &ctx, const QString &script, const QString &voiceId,
                             const QString &lang, double exaggeration,
                             const drift::SpeechOptions &options, const QString &rules, double base,
                             double span, const QString &status, QStringList *missing, QString *err);
    // The model-lane body shared by generate and preview: speaks `script` into `path`.
    void synthesize(JobContext &ctx, const QString &script, const QString &voiceId,
                    const QString &lang, double exaggeration,
                    const drift::SpeechOptions &options, const QString &rules,
                    const QString &path, QStringList *missing);
    void finishSuggestion(const QString &script, const QStringList &allowed, const QByteArray &body,
                          const QString &networkError);
    void setSuggesting(bool on);
    static drift::SpeechOptions speechOptions(const QVariantMap &options);
    QString takeKeyFor(const QString &text, const QString &voiceId, const QString &lang,
                       double exaggeration, const drift::SpeechOptions &options) const;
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
};
