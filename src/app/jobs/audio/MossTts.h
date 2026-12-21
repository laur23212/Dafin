#pragma once

#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <atomic>
#include <functional>
#include <vector>

class QProcess;

namespace dafin::speech {

// Dafin: MOSS-TTS v1.5 (OpenMOSS, Apache-2.0) through openmoss's moss-tts-server (Apache-2.0, a
// C++ program on llama.cpp; no Python). 31 languages including Romanian, and it copies a voice from
// a short recording, so tone samples work with it. Large: the Local Transformer v1.5 at 8 bits is
// about 9.1 GB (4.6 GB backbone, 4.5 GB audio sidecar), and it is only practical with a graphics
// card. On cards under 12 GB the sidecar runs on the processor (auxOnProcessor), which is slower.
//
// Two add-ons (DirectAddons): the program ("moss-tts-server", Windows and Linux builds from
// openmoss's GitHub releases) and the model ("tts-moss": the backbone .gguf with its .extras.gguf
// beside it). The server runs like llama-server for the local chat: started on first use, on
// 127.0.0.1 and a free port, stopped after ten minutes unused and when Dafin quits.

// The two halves, as installed. Empty when missing.
QString mossServerPath();
QString mossModelPath();

// The server process. Lives on the GUI thread; waitReady() may be called from any thread.
class MossServer : public QObject
{
    Q_OBJECT
public:
    static constexpr int kIdleStopMs = 10 * 60 * 1000;
    static constexpr int kStartTimeoutMs = 5 * 60 * 1000; // 9 GB from a slow disk

    explicit MossServer(QObject *parent = nullptr);
    ~MossServer() override;

    // Starts the server if needed and blocks the calling (worker) thread until it answers /health,
    // fails, `keepWaiting` returns false, or the start times out. Never call it on the GUI thread.
    bool waitReady(const std::function<bool()> &keepWaiting, int *port, QString *error);
    // Restarts the idle timer (thread-safe).
    void touch();

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    // The graphics card's memory in GB (LocalLlm's probe, set by main.cpp); 0 when unknown.
    void setGraphicsMemory(std::function<double()> vramGb) { m_vramGb = std::move(vramGb); }
    // The audio part (embeddings, heads, codec: the 4.5 GB sidecar) goes on the processor unless the
    // card holds both halves with room to spare: openmoss's --aux-cpu. An 8 GB card fits the 4.6 GB
    // backbone alone. DAFIN_MOSS_AUX_CPU=0 or 1 overrides it.
    static constexpr double kBothOnCardGb = 12.0;
    bool auxOnProcessor() const;

private:
    enum State { Off, Pending, Starting, Ready, Failed };
    void pollHealth();
    void fail(const QString &error);
    void kill();

    QPointer<QProcess> m_process;
    QTimer m_health;
    QTimer m_idle;
    qint64 m_startedAt = 0;
    std::atomic<int> m_state{Off};
    std::atomic<int> m_port{0};
    mutable QMutex m_errorMutex;
    QString m_error;
    QString m_outputTail;
    std::function<double()> m_vramGb;
};

// One synthesis client. Synchronous, for a worker thread.
class MossTts
{
public:
    static constexpr int kSampleRate = 48000;

    explicit MossTts(MossServer *server);

    // ISO 639 codes of the 31 languages of MOSS-TTS v1.5.
    static QStringList supportedLanguages();
    // The name the model's prompt wants ("Romanian"); the code itself when unknown.
    static QString languageName(const QString &code);
    static bool isInstalled();

    struct Options
    {
        // A recording of the voice to copy (any rate, mono); none uses the model's own voice.
        std::vector<float> reference;
        int referenceRate = 0;
        QString referenceText; // what the recording says, when known: closer copies
        QJsonObject sampling;     // the server's "sampling" fields; empty keys keep its defaults
        int maxNewTokens = 0;     // 0: the server's (4096)
        int tokenCount = 0;       // a length to aim for, 12.5 a second; 0: none
        qint64 seed = -1;         // -1: random
    };

    // Mono (the model's stereo is mixed down) at *sampleRate, which the server states (48 kHz for
    // MOSS-TTS v1.5). progress(0..1) returning false cancels: empty result, *err untouched.
    std::vector<float> synthesize(const QString &text, const QString &lang, const Options &options,
                                  const std::function<bool(double)> &progress, int *sampleRate,
                                  QString *err);

private:
    MossServer *m_server = nullptr;
};

// 16-bit PCM WAV of mono float samples, for the reference upload.
QByteArray wavBytes(const std::vector<float> &mono, int rate);

} // namespace dafin::speech
