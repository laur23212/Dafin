#pragma once

#include "engine/audio/AudioRecorder.h"
#include "engine/ml/speech/tts/ChatterboxTts.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QString>
#include <QUrl>

#include <optional>
#include <vector>

class AppController;
class TtsController;

// Voices for Chatterbox: the model's "Default", voices from voice packs (Extras add-ons of kind
// "tts-voices", one folder per voice with voice.json and reference.flac or .wav; see
// docs/voice-packs.md), and one folder per cloned voice under
// <AppDataLocation>/voices/<uuid>/ holding voice.json, reference.flac (24 kHz mono) and
// conditioning.bin. The conditioning is a cache of the speech encoder's output; the reference is
// what is authoritative, so a model update re-encodes it. Reached from QML as EditorState.voices.
class VoiceLibrary : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(double recordingSeconds READ recordingSeconds NOTIFY recordingSecondsChanged)
    Q_PROPERTY(double level READ level NOTIFY levelChanged)
    Q_PROPERTY(bool encoding READ encoding NOTIFY encodingChanged)
    // Bumped whenever a tone sample is added or removed, for bindings on tonesOf().
    Q_PROPERTY(int toneRevision READ toneRevision NOTIFY tonesChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        BuiltInRole,
        SourceRole,
        CreatedRole,
    };

    static constexpr double kMinReferenceSeconds = 3.0;
    static constexpr double kMaxReferenceSeconds = 20.0;

    VoiceLibrary(AppController *app, TtsController *tts, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool recording() const { return m_recorder.isRecording(); }
    double recordingSeconds() const { return m_recorder.recordedSeconds(); }
    double level() const { return m_recorder.audioLevel(); }
    bool encoding() const { return m_encoding; }
    int toneRevision() const { return m_toneRevision; }

    // [inSeconds, outSeconds) of any audio or video file; a longer range keeps its first 20 s.
    // Both return the encode job id, or empty when nothing was started (error() says why). The
    // job result is {voice, name}.
    Q_INVOKABLE QString addFromMedia(const QString &path, double inSeconds, double outSeconds,
                                     const QString &name);
    Q_INVOKABLE QString addFromFile(const QString &path, const QString &name);
    Q_INVOKABLE void rename(const QString &id, const QString &name);
    Q_INVOKABLE void remove(const QString &id);
    // Where the reference recording can be played from; empty when the voice has none.
    Q_INVOKABLE QUrl referenceUrl(const QString &id) const;
    Q_INVOKABLE QString nameFor(const QString &id) const;
    Q_INVOKABLE int indexOfId(const QString &id) const;
    // Shipped voices cannot be renamed or deleted.
    Q_INVOKABLE bool isBuiltIn(const QString &id) const;

    Q_INVOKABLE void startRecording();
    Q_INVOKABLE void stopRecordingAndAdd(const QString &name);
    Q_INVOKABLE void cancelRecording();

    // Tone and reading-style samples (ids from drift::speechTones()): one more recording of the
    // same voice, read in that way. A new one replaces the old. Same jobs as a new voice.
    Q_INVOKABLE QStringList tonesOf(const QString &voiceId) const;
    Q_INVOKABLE QString addToneFromMedia(const QString &voiceId, const QString &tone, const QString &path,
                                         double inSeconds, double outSeconds);
    Q_INVOKABLE QString addToneFromFile(const QString &voiceId, const QString &tone, const QString &path);
    Q_INVOKABLE void stopRecordingAndAddTone(const QString &voiceId, const QString &tone);
    // Only samples the user added; a voice pack's own stay.
    Q_INVOKABLE bool canRemoveTone(const QString &voiceId, const QString &tone) const;
    Q_INVOKABLE void removeTone(const QString &voiceId, const QString &tone);
    Q_INVOKABLE QUrl toneReferenceUrl(const QString &voiceId, const QString &tone) const;

    // Blocking: loads the model if needed and re-encodes a stale cache. Worker threads only.
    // `tone` empty: the voice's own recording.
    std::optional<drift::VoiceConditioning> conditioning(const QString &id, QString *err,
                                                         const QString &tone = {});

public slots:
    // Voice packs installed or removed in Extras.
    void reloadShipped(const QString &kind = QStringLiteral("tts-voices"));

    static bool writeFlac24k(const QString &path, const std::vector<float> &pcm, QString *err);
    // Dafin: mono FLAC at any rate (Supertonic speaks at 44.1 kHz, MOSS at 48 kHz).
    static bool writeFlac(const QString &path, const std::vector<float> &pcm, int sampleRate, QString *err);
    // The recording a voice (or its tone sample) is copied from, for engines that copy from the
    // recording itself (MOSS). Reads only the disk, so worker threads may call it. "Default" is
    // Chatterbox's own default voice when that model is installed; empty when there is none.
    static QString recordingFor(const QString &voiceId, const QString &tone = {});

signals:
    void recordingChanged();
    void recordingSecondsChanged();
    void levelChanged();
    void encodingChanged();
    void voiceAdded(const QString &id);
    void toneAdded(const QString &voiceId, const QString &tone);
    void tonesChanged();
    void error(const QString &message);

private:
    struct Entry
    {
        QString id;
        QString name;
        QString source;
        QDateTime created;
        bool builtIn = false;
        QString reference; // shipped voices only
    };

    // `tone` empty: a new voice called `name`; otherwise a tone sample for `voiceId`.
    QString addVoice(const QString &path, double inSeconds, double outSeconds, const QString &name,
                     const QString &source, bool removeSource, const QString &voiceId = {},
                     const QString &tone = {});
    void setEncoding(bool encoding);

    AppController *m_app = nullptr;
    TtsController *m_tts = nullptr;
    drift::AudioRecorder m_recorder;
    QList<Entry> m_entries;
    bool m_encoding = false;
    int m_toneRevision = 0;
    QString m_recordingPath;
};
