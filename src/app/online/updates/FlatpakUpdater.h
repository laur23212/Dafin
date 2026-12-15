#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

// Dafin: updates for Linux copies that run inside Flatpak.
//
// Dafin's own Flatpak (io.github.laur23212.Dafin, from the Dafin repository on GitHub Pages) is
// updated by Flatpak, not by UpdateChecker. This asks the Flatpak portal
// (org.freedesktop.portal.Flatpak, CreateUpdateMonitor) to say when a newer build is in the
// repository, installs it through the same portal when the user presses Update (no terminal, no
// extra sandbox permission), and starts the new version on Restart (flatpak-spawn
// --latest-version). Where the portal is missing or too old, Settings shows the flatpak update
// command to copy instead. GNOME Software and KDE Discover keep updating it in the background too.
//
// A Flatpak that was not built as one (an AppImage repacked by hand) cannot update itself at all:
// converted() is true there, and Settings shows how to install Dafin's own Flatpak once.
class FlatpakUpdater : public QObject
{
    Q_OBJECT
    // True in Dafin's own Flatpak build (DRIFT_DISTRIBUTION flatpak or flathub, inside a sandbox).
    Q_PROPERTY(bool active READ active CONSTANT)
    // True in a Flatpak sandbox whose build is not a Flatpak build (a repacked AppImage).
    Q_PROPERTY(bool converted READ converted CONSTANT)
    // "checking" (asking the portal), "idle" (up to date), "available", "updating", "done"
    // (installed; restart to use it), "failed" (see error), "unsupported" (no update portal).
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // The terminal command that updates Dafin's Flatpak.
    Q_PROPERTY(QString updateCommand READ updateCommand CONSTANT)
    // The commands that install Dafin's Flatpak (and add its repository), one per line.
    Q_PROPERTY(QString installCommands READ installCommands CONSTANT)
    // The page with the same instructions.
    Q_PROPERTY(QString instructionsUrl READ instructionsUrl CONSTANT)

public:
    explicit FlatpakUpdater(bool flatpakBuild, QObject *parent = nullptr);

    bool active() const { return m_active; }
    bool converted() const { return m_converted; }
    QString state() const { return m_state; }
    qreal progress() const { return m_progress; }
    QString error() const { return m_error; }
    QString updateCommand() const;
    QString installCommands() const;
    QString instructionsUrl() const;

    // Starts watching for updates. Does nothing outside Dafin's own Flatpak.
    void start();

    Q_INVOKABLE void update();
    // Quits Dafin (through the normal close, so unsaved work is asked about) and starts the newly
    // installed version.
    Q_INVOKABLE void restart();
    Q_INVOKABLE void copyToClipboard(const QString &text) const;

signals:
    void stateChanged();
    // A newer version can be installed (emitted once per new version).
    void updateFound();
    // The user pressed Restart: close the main window.
    void quitRequested();

private slots:
    void onUpdateAvailable(const QVariantMap &info);
    void onProgress(const QVariantMap &info);

private:
    void setState(const QString &state, const QString &error = QString());
    void launchLatestVersion();

    bool m_active = false;
    bool m_converted = false;
    bool m_relaunch = false;
    QString m_state = QStringLiteral("unsupported");
    qreal m_progress = 0;
    QString m_error;
    QString m_monitorPath;
    QString m_announcedCommit;
};
