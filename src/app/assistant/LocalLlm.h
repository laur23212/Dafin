#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class AddonManager;
class QProcess;
class QNetworkAccessManager;

namespace dafin::assistant {

// Dafin local AI: runs a chat model on this computer with llama.cpp's server (llama-server), for
// AI Assist, AI Fill and the search-bar chat ("On this computer", no key, nothing uploaded), and
// for the AI Chat page outside Dafin (the server's own web page, opened in the browser).
//
// Models and engines are add-ons (DirectAddons: kind "llm-model" and "llama-server"). The server
// starts on first use, listens on 127.0.0.1 only, on a free port, and stops after ten minutes
// without use so the memory goes back to the editor. Off in low-spec mode like every local AI tool.
//
// Which models this computer can run comes from its RAM and its graphics card's own memory
// (fitFor): "good" (answers in seconds), "slow" (works, but each answer takes a while) or
// "tooBig" (would not load, or would make the computer crawl).
class LocalLlm : public QObject
{
    Q_OBJECT
    // One row per chat model Dafin offers: {id, name, params, use, quant, sizeBytes, approxGb,
    // minRamGb, comfortRamGb, tier, installed, fit, fitText, recommended, active}.
    Q_PROPERTY(QVariantList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(QString recommendedId READ recommendedId NOTIFY modelsChanged)
    // The model the server runs (an installed model id); the best installed one when unset.
    Q_PROPERTY(QString activeModel READ activeModel WRITE setActiveModel NOTIFY modelsChanged)
    // An engine and at least one model are installed.
    Q_PROPERTY(bool available READ available NOTIFY modelsChanged)
    Q_PROPERTY(bool anyModelInstalled READ anyModelInstalled NOTIFY modelsChanged)
    // Use the graphics-card engine when it is installed (default on).
    Q_PROPERTY(bool useGpu READ useGpu WRITE setUseGpu NOTIFY modelsChanged)
    // Add the "Dafin AI Chat" desktop shortcut when a model is installed (default on).
    Q_PROPERTY(bool addChatShortcut READ addChatShortcut WRITE setAddChatShortcut NOTIFY modelsChanged)
    Q_PROPERTY(bool chatShortcutExists READ chatShortcutExists NOTIFY modelsChanged)
    // "off" | "starting" | "ready" | "error"
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(double ramGb READ ramGb NOTIFY hardwareChanged)
    Q_PROPERTY(double vramGb READ vramGb NOTIFY hardwareChanged)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY hardwareChanged)
    Q_PROPERTY(bool gpuEngineAvailable READ gpuEngineAvailable CONSTANT)
    // Other local AI servers found by detectServers(): [{id: "ollama"|"lmstudio", name, baseUrl,
    // models: [ids]}]. Empty until detected.
    Q_PROPERTY(QVariantList externalServers READ externalServers NOTIFY externalChanged)
    Q_PROPERTY(bool detecting READ detecting NOTIFY externalChanged)
    // Model updates: "start" (when Dafin starts, at most once a day; default), "weekly" or "never".
    Q_PROPERTY(QString updateCheck READ updateCheck WRITE setUpdateCheck NOTIFY updatesChanged)
    // Ask before downloading an update (default on); off: an update that runs well starts at once.
    Q_PROPERTY(bool askBeforeDownload READ askBeforeDownload WRITE setAskBeforeDownload NOTIFY updatesChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY updatesChanged)
    // The update on offer, or {}: {id, name, fromId, fromName, sizeBytes, use, fitText}. Stays until
    // it is installed or skipped (the bell keeps a row for it); "Not now" hides it until next start.
    Q_PROPERTY(QVariantMap pendingUpdate READ pendingUpdate NOTIFY updatesChanged)
    Q_PROPERTY(QString lastCheckText READ lastCheckText NOTIFY updatesChanged)
    // Where new models are installed: a folder the user picked (e.g. on a second drive), or "" for
    // Dafin's own data folder. Models go into "<folder>/Dafin AI models/<model>". The engine is small
    // and stays in Dafin's data folder.
    Q_PROPERTY(QString modelFolder READ modelFolder NOTIFY modelFolderChanged)
    // The folder new models really go to (the picked one, or Dafin's data folder), and its free space.
    Q_PROPERTY(QString modelFolderShown READ modelFolderShown NOTIFY modelFolderChanged)
    Q_PROPERTY(double modelFolderFreeGb READ modelFolderFreeGb NOTIFY modelFolderChanged)

public:
    static constexpr int kIdleStopMs = 10 * 60 * 1000;
    static constexpr int kStartTimeoutMs = 4 * 60 * 1000; // a large model on a slow disk
    static constexpr char kServedName[] = "dafin-local";

    // `addons` may be null (the AI Chat launcher): then install() does nothing.
    explicit LocalLlm(AddonManager *addons, QObject *parent = nullptr);
    ~LocalLlm() override;

    QVariantList models() const;
    QString recommendedId() const;
    QString activeModel() const;
    void setActiveModel(const QString &id);
    bool available() const;
    bool anyModelInstalled() const;
    bool useGpu() const;
    void setUseGpu(bool use);
    bool addChatShortcut() const;
    void setAddChatShortcut(bool add);
    bool chatShortcutExists() const;
    QString state() const { return m_state; }
    QString statusText() const { return m_statusText; }
    double ramGb() const { return m_ramGb; }
    double vramGb() const { return m_vramGb; }
    QString gpuName() const { return m_gpuName; }
    bool gpuEngineAvailable() const;
    QVariantList externalServers() const { return m_external; }
    bool detecting() const { return m_detecting > 0; }

    // For AssistantController: the OpenAI-compatible address while the server runs.
    QString baseUrl() const;
    QString servedModelName() const { return QString::fromLatin1(kServedName); }
    // The conversation window the server is started with (tokens): 8192 under 7 GB of RAM,
    // 16384 up to 16 GB, 32768 from 16 GB or on a graphics card. Qwen3.5 and newer keep most
    // layers free of a growing cache, so a bigger window costs little memory.
    int contextSize() const;
    // A small model (0.8B, 2B) or a small window: AI Assist gives it the short form of the
    // editing knowledge (resources/localai/taste-engine-lite.md) instead of the full SKILL.md,
    // which it can still open with read_skill_file.
    bool wantsLightKnowledge() const;
    static int contextFor(double ramGb, bool onGpu);
    // Starts the server when needed and calls `done` once it answers (or failed). Restarts the
    // idle timer. Several callers can wait at once.
    void ensureRunning(const std::function<void(bool ok, const QString &error)> &done);
    // Keeps the server from stopping for being idle (a request just used it).
    void touch();

    // {fit: "good"|"slow"|"tooBig", text, needGb, onGpu}
    Q_INVOKABLE QVariantMap fitFor(const QString &id) const;
    // Installs a model (and the engine it needs; the graphics-card one when this computer has a
    // graphics card with enough memory and useGpu is on).
    Q_INVOKABLE void install(const QString &id);
    Q_INVOKABLE void uninstall(const QString &id);
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // Opens the AI Chat page (llama-server's own chat) in the browser, starting the server first.
    // The server then stays up until Dafin closes.
    Q_INVOKABLE void openChat();
    // Creates (or refreshes) the "Dafin AI Chat" shortcut on the desktop and in the app menu.
    Q_INVOKABLE bool createChatShortcut();
    Q_INVOKABLE void removeChatShortcut();
    // Looks for Ollama (127.0.0.1:11434) and LM Studio (127.0.0.1:1234) and lists their models.
    Q_INVOKABLE void detectServers();
    // The "your local AI is ready" tour is shown once, after the first model is installed.
    Q_INVOKABLE bool introPending() const;
    Q_INVOKABLE void markIntroShown();

    QString modelFolder() const;
    QString modelFolderShown() const;
    double modelFolderFreeGb() const;
    // Chooses where new models are installed ("" = Dafin's data folder). Returns "" when it is
    // set, otherwise why not (not a folder, cannot write there). Models already installed stay
    // where they are.
    Q_INVOKABLE QString setModelFolder(const QString &path);
    // Free space in the model folder minus what installing `id` needs, in GB; negative = too little.
    Q_INVOKABLE double spaceLeftAfter(const QString &id) const;
    // For the "Where to install?" window: Dafin's own models folder, the free space (GB) on the
    // drive holding `folder` ("" = Dafin's own folder), and the install itself in that folder.
    // installIn() returns "" once the download has started, otherwise why not (folder refused,
    // not enough space). A folder that works is remembered as the one for the next models.
    Q_INVOKABLE QString defaultFolderShown() const;
    Q_INVOKABLE double freeGbIn(const QString &folder) const;
    Q_INVOKABLE QString installIn(const QString &id, const QString &folder);

    QString updateCheck() const;
    void setUpdateCheck(const QString &mode);
    bool askBeforeDownload() const;
    void setAskBeforeDownload(bool ask);
    bool checking() const { return m_checking; }
    QVariantMap pendingUpdate() const { return m_dismissed ? QVariantMap() : m_pending; }
    QString lastCheckText() const;
    // Fetches the model list from GitHub, adds new models, and works out whether a newer model in
    // the size class of the one in use runs on this PC. `manual`: say so when there is nothing new.
    Q_INVOKABLE void checkForUpdates(bool manual = true);
    // Installs the offered model (and a newer engine if there is one), switches to it once it has
    // started once, then offers to remove the old one.
    Q_INVOKABLE void applyUpdate();
    Q_INVOKABLE void skipUpdate();
    Q_INVOKABLE void dismissUpdate();

    // Pure helpers, public for tests.
    // The newest model in `current`'s size class (tier) that is newer (generation), not installed,
    // not skipped and not too big for this PC; {} when there is none.
    static QVariantMap findUpgrade(const QVariantMap &current, const QVariantList &rows, const QStringList &skipped);
    struct Hardware
    {
        double ramGb = 0;
        double vramGb = 0;
    };
    static QVariantMap fit(double approxGb, int minRamGb, int comfortRamGb, int tier, const Hardware &hw,
                           bool gpuEngine);
    static QString pickRecommended(const QVariantList &rows);
    static QVariantList parseOllamaTags(const QByteArray &json);
    static QVariantList parseOpenAiModels(const QByteArray &json);

signals:
    void modelsChanged();
    void modelFolderChanged();
    void stateChanged();
    void hardwareChanged();
    void externalChanged();
    // The first chat model on this computer finished installing: Dafin shows where to use it.
    void firstModelReady();
    // Any chat model finished installing (AssistantController switches to "On this computer" when
    // nothing else is set up).
    void modelInstalled(const QString &id);
    void updatesChanged();
    // A check found an update (shown once as a pop-up with Update…; the bell keeps its row).
    void updateFound(const QVariantMap &update);
    // Something to tell about updates: "info" (manual check, nothing new), "success", "error".
    void updateMessage(const QString &severity, const QString &text);
    // The new model started fine and is now in use; the old one can be removed.
    void updateInstalled(const QString &name, const QString &oldId, const QString &oldName);

private:
    QString enginePath() const;
    QString modelPath(const QString &id) const;
    QStringList serverArguments(const QString &model, int port) const;
    void launch(bool allowGpu);
    void pollHealth();
    void finishStart(bool ok, const QString &error);
    // Ends the server process without touching the state shown.
    void killServer();
    void setState(const QString &state, const QString &text);
    void probeHardware();
    QString shortcutPath() const;
    QString appMenuShortcutPath() const;
    void maybeCheckAtStart();
    void computePending(bool announce);
    void finishUpdate(const QString &newId);

    QPointer<AddonManager> m_addons;
    QProcess *m_process = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QTimer m_idle;
    QTimer m_health;
    int m_port = 0;
    qint64 m_startedAt = 0;
    bool m_onGpu = false;
    bool m_keepAlive = false;
    QString m_state = QStringLiteral("off");
    QString m_statusText;
    QString m_stderrTail;
    QList<std::function<void(bool, const QString &)>> m_waiting;
    double m_ramGb = 0;
    double m_vramGb = 0;
    QString m_gpuName;
    QVariantList m_external;
    int m_detecting = 0;
    bool m_hadModel = false;
    bool m_checking = false;
    bool m_checkManual = false;
    bool m_dismissed = false;
    QVariantMap m_pending;
    QString m_updatingTo;   // the model applyUpdate() is installing
    QString m_updatingFrom; // the one it replaces
};

// `Dafin --ai-chat`: a small window that starts the local model and opens the AI Chat page in the
// browser, without the editor. What the desktop shortcut runs. Returns the exit code.
int runChatLauncher(int argc, char *argv[]);

} // namespace dafin::assistant
