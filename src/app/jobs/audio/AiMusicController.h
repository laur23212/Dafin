#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class AppController;
class AddonManager;

// Dafin: Audio › AI music, reached from QML as the AiMusic singleton. Lists the three song models
// (ACE-Step 1.5, HeartMuLa, YuE2) with what this computer can do with each, says which add-ons a
// one-click install needs (the model and, when none is installed yet, the right build of the
// audio.cpp engine for this computer), and makes a song: one audiocpp_cli run on JobRegistry's
// model lane (so it never shares the graphics card with another local model), then the WAV is
// imported into Media, or onto the timeline at the playhead, with what made it recorded on the
// asset (model, licence, style, lyrics, seed).
class AiMusicController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QVariantList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(bool engineInstalled READ engineInstalled NOTIFY modelsChanged)
    // Make songs on the processor even with a graphics card (slow; for cards that run out of memory).
    Q_PROPERTY(bool forceProcessor READ forceProcessor WRITE setForceProcessor NOTIFY modelsChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY progressChanged)
    // The last song made in this session, its seed and the model that made it, for "Again with this seed".
    Q_PROPERTY(QVariantMap lastSong READ lastSong NOTIFY finished)

public:
    explicit AiMusicController(AppController *app, AddonManager *addons, QObject *parent = nullptr);

    // Graphics memory and RAM in GB (LocalLlm's probe, set by main.cpp); 0 when unknown.
    void setHardware(std::function<double()> vramGb, std::function<double()> ramGb);

    QVariantList models() const;
    bool engineInstalled() const;
    bool forceProcessor() const;
    void setForceProcessor(bool on);
    bool running() const { return !m_jobId.isEmpty(); }
    double progress() const { return m_progress; }
    QString status() const { return m_status; }
    QVariantMap lastSong() const { return m_lastSong; }

    // The add-ons to install for this model: the model, and first the engine build this computer
    // should have when no engine is installed (the graphics-card build when a card with at least
    // 4 GB was found, else the processor build).
    Q_INVOKABLE QStringList installIds(const QString &modelId) const;
    // Starts a song. Returns the job id, or "" (the reason comes as finished(false, message)).
    // seed < 0: a new random seed. place: onto the timeline at the playhead, else into Media only.
    Q_INVOKABLE QString generate(const QString &modelId, const QString &style, const QString &lyrics, int seconds,
                                 bool instrumental, double seed, bool place);
    Q_INVOKABLE void cancel();
    // Re-reads what is installed (after an install or uninstall).
    Q_INVOKABLE void refresh();

signals:
    void modelsChanged();
    void runningChanged();
    void progressChanged();
    void finished(bool ok, const QString &message);

private:
    void setProgress(double fraction, const QString &status);
    void endJob();
    // Reads what is installed and where each model would run; models() returns this copy, so the
    // panel's bindings do not search the add-on folders every time they read it.
    QVariantList buildModels() const;

    AppController *m_app = nullptr;
    AddonManager *m_addons = nullptr;
    std::function<double()> m_vramGb;
    std::function<double()> m_ramGb;
    QString m_jobId;
    double m_progress = 0.0;
    QString m_status;
    QVariantMap m_lastSong;
    mutable QVariantList m_models;
    mutable bool m_modelsRead = false;
};
