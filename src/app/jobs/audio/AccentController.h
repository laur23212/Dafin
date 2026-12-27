#pragma once

#include "app/jobs/audio/AccentEngine.h"
#include "core/base/Time.h"
#include "engine/ml/speech/transcription/WhisperTranscriber.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <functional>

class AppController;
class QTimer;

// Dafin: AI › Improve accent, reached from QML as EditorState.accent. Changes the accent of a voice
// recording on the timeline, on this computer (AccentEngine.h says how), and puts the result in the
// clip's place: timing, volume dots, fades, speed and effects stay, and a video still playing its
// own sound gets it separated onto an audio track first. One undo step, for one clip or a whole
// track.
//
// Clips cut from one recording are converted together and share one new file. Beside that file
// goes a small .json with the original it came from: a second accent starts from the original again
// (never from the first result), and "Use the original" puts it back even after a restart.
class AccentController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY progressChanged)
    // The last run's outcome, for the panel; empty while one is going.
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY messageChanged)
    // {id, name, hint, neutral, ready, fits, where}: `fits` false says why in `where`.
    Q_PROPERTY(QVariantList accents READ accents NOTIFY accentsChanged)
    Q_PROPERTY(bool anyReady READ anyReady NOTIFY accentsChanged)
    // The accent engine exists for this kind of computer (64-bit Windows and Linux); else hide it all.
    Q_PROPERTY(bool available READ available NOTIFY accentsChanged)
    // What can be converted: the selected clip, then each track with sound on it.
    // {value: "clip" | "track:<index>", label, clips}
    Q_PROPERTY(QVariantList targets READ targets NOTIFY targetsChanged)
    Q_PROPERTY(QString lastAccent READ lastAccent WRITE setLastAccent NOTIFY lastAccentChanged)
    // Whose melody a chosen accent has: "mine" (the default), "reader" or "mine-ai" (Vevo2,
    // non-commercial). intonations() lists what an accent offers; where it does not offer this one,
    // "mine" is used.
    Q_PROPERTY(QString intonation READ intonation WRITE setIntonation NOTIFY accentsChanged)
    // The words heard in the target last read or converted: {time, text}. Editable: what they say is
    // what a chosen accent reads out.
    Q_PROPERTY(QVariantList words READ words NOTIFY wordsChanged)
    // The target `words` belongs to.
    Q_PROPERTY(QString wordsTarget READ wordsTarget NOTIFY wordsChanged)
    // The recording is in another language than the chosen accent; improve(…, true) goes on anyway.
    Q_PROPERTY(bool otherLanguage READ otherLanguage NOTIFY messageChanged)

public:
    // Speech recognition, replaceable by the tests.
    using Transcriber = std::function<drift::WhisperResult(
        const std::vector<float> &pcm16k, const std::function<bool(double, const QString &)> &progress,
        const QString &language)>;

    explicit AccentController(AppController *app, QObject *parent = nullptr);

    // Graphics memory and RAM in GB (LocalLlm's probe, set by main.cpp); 0 when unknown.
    void setHardware(std::function<double()> vramGb, std::function<double()> ramGb);

    bool running() const { return !m_jobId.isEmpty(); }
    double progress() const { return m_progress; }
    QString status() const { return m_status; }
    QString message() const { return m_message; }
    bool failed() const { return m_failed; }
    QVariantList accents() const;
    bool anyReady() const;
    bool available() const;
    QVariantList targets() const { return m_targets; }
    QString lastAccent() const;
    void setLastAccent(const QString &id);
    QString intonation() const;
    void setIntonation(const QString &id);
    QVariantList words() const;
    QString wordsTarget() const { return m_wordsTarget; }
    bool otherLanguage() const { return m_otherLanguage; }

    // The add-ons this accent still needs on this computer.
    Q_INVOKABLE QStringList installIds(const QString &accentId) const;
    Q_INVOKABLE bool isReady(const QString &accentId) const;
    // {id, name, hint, nonCommercial}; empty for the neutral accent, which always keeps the speaker's.
    Q_INVOKABLE QVariantList intonations(const QString &accentId) const;
    // This clip has a recording to convert.
    Q_INVOKABLE bool canImprove(int trackIndex, int clipIndex) const;
    // Starts; false says why in `message` (and as a toast). `anyLanguage` skips the language check.
    Q_INVOKABLE bool improve(const QString &target, const QString &accentId, bool anyLanguage = false);
    Q_INVOKABLE bool improveClip(int trackIndex, int clipIndex, const QString &accentId, bool anyLanguage = false);
    // Only writes down what is said, for checking before the voice says it.
    Q_INVOKABLE bool readWords(const QString &target, const QString &accentId, bool anyLanguage = false);
    Q_INVOKABLE void setWord(int index, const QString &text);
    // A clip in the target plays a converted recording whose original is still there.
    Q_INVOKABLE bool canRestore(const QString &target) const;
    Q_INVOKABLE bool restore(const QString &target);
    Q_INVOKABLE void cancel();
    // The target for one clip, as improve() takes it ("clip:<id>").
    Q_INVOKABLE QString targetForClip(int trackIndex, int clipIndex) const;
    // "clip" as the clip selected now; any other target unchanged. What wordsTarget compares to.
    Q_INVOKABLE QString resolved(const QString &target) const;
    Q_INVOKABLE void refresh();

    // Tests: these tools and this speech recognition instead of the installed ones.
    void setForTesting(const dafin::accent::Tools &tools, Transcriber transcriber);

signals:
    void runningChanged();
    void progressChanged();
    void messageChanged();
    void accentsChanged();
    void targetsChanged();
    void lastAccentChanged();
    void wordsChanged();
    void finished(bool ok, const QString &message);

private:
    // One clip to convert, with the recording it plays, traced back to the original.
    struct Source
    {
        QString clipId;        // the clip that is heard (a video's separated sound: the audio clip)
        QString path;          // as the clip has it now, to notice a change while the job runs
        drift::TimeUs srcIn = 0;
        drift::TimeUs srcOut = 0;
        QString original;      // the recording to convert…
        int stream = 0;
        drift::TimeUs in = 0;  // …and the part of it this clip plays
        drift::TimeUs out = 0;
        QString assetId;       // the original's, to give back on restore
    };
    // A stretch of one recording: the clips' parts of it, joined where they touch.
    struct Window
    {
        QString original;
        int stream = 0;
        drift::TimeUs in = 0;
        drift::TimeUs out = 0;
        QString assetId;
        QString file; // the converted file
        QString key() const;
    };
    struct Heard
    {
        QString language;
        QList<dafin::accent::Phrase> phrases;
    };

    QList<Source> collect(const QString &target) const;
    static QList<Window> windowsOf(const QList<Source> &sources);
    bool start(const QString &target, const QString &accentId, bool anyLanguage, bool wordsOnly);
    bool refuse(const QString &message, bool otherLanguage = false);
    void say(const QString &message, bool failed, bool otherLanguage = false);
    void setProgress(double fraction, const QString &status);
    bool land(const QList<Source> &sources, const QList<Window> &windows, const QString &accentName,
              QString *message);
    void showWords(const QString &target);
    void refreshTargets();
    dafin::accent::Tools tools() const;
    dafin::accent::Melody melodyFor(const dafin::accent::Accent &accent) const;

    AppController *m_app = nullptr;
    QTimer *m_targetTimer = nullptr;
    std::function<double()> m_vramGb;
    std::function<double()> m_ramGb;
    dafin::accent::Tools m_testTools;
    Transcriber m_transcriber;
    bool m_testing = false;

    QString m_jobId;
    double m_progress = 0.0;
    QString m_status;
    QString m_message;
    bool m_failed = false;
    bool m_otherLanguage = false;
    QVariantList m_targets;

    // What was heard, by window, with the user's corrections; kept for the session.
    QHash<QString, Heard> m_heard;
    QString m_wordsTarget;
    struct WordRef
    {
        QString key;
        int phrase = 0;
        double at = 0; // seconds into the recording, for the panel
    };
    QList<WordRef> m_wordRefs;
};
