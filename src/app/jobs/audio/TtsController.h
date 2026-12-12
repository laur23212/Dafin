#pragma once

#include "engine/ml/speech/tts/ChatterboxTts.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>

class AppController;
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

public:
    static constexpr int kMaxTakes = 5;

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
    void pronunciationsChanged();

private:
    struct Take
    {
        QString path;
        quint32 seed = 0;
    };
    // The model-lane body shared by generate and preview: speaks `script` into `path`.
    void synthesize(JobContext &ctx, const QString &script, const QString &voiceId,
                    const QString &lang, double exaggeration,
                    const drift::SpeechOptions &options, const QString &path);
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
};
