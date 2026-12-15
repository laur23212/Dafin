import QtQuick
import QtQuick.Controls.Basic
import Drift

// Settings > Updates (Dafin). Dafin looks for a newer release on GitHub (laur23212/Dafin): the
// status line says whether this copy is up to date or an update is available, "Check for updates"
// asks right away, and the slider sets how often the automatic check runs. An installed copy
// downloads and installs a release from here — the installer is checked against its SHA-256, runs
// when Dafin restarts, and starts Dafin again. A portable copy is told about new versions too, but
// gets them from the releases page.
SettingsPage {
    id: page

    pageId: "updates"
    title: qsTr("Updates")

    // Dafin: the updater's own phase ("checking" reads as idle or available here).
    readonly property string phase: Updates.phase === "checking"
                                    ? (Updates.updateAvailable ? "available" : "idle")
                                    : Updates.phase

    // Hours between automatic checks, the slider's stops. 0 is every start.
    readonly property var intervalStops: [0, 6, 12, 24, 72, 168, 336, 720]
    function intervalLabel(hours) {
        switch (hours) {
        case 0: return qsTr("Every time Dafin starts")
        case 6: return qsTr("Every 6 hours")
        case 12: return qsTr("Every 12 hours")
        case 24: return qsTr("Once a day")
        case 72: return qsTr("Every 3 days")
        case 168: return qsTr("Once a week")
        case 336: return qsTr("Every 2 weeks")
        case 720: return qsTr("Once a month")
        }
        return qsTr("Every %n hour(s)", "", hours)
    }
    function stopFor(hours) {
        let best = 0
        for (let i = 0; i < intervalStops.length; ++i) {
            if (Math.abs(intervalStops[i] - hours) < Math.abs(intervalStops[best] - hours))
                best = i
        }
        return best
    }

    // "Up to date" / "Update available" — the one line that answers the question.
    readonly property string statusText: Updates.checking ? qsTr("Checking for updates…")
                                         : Updates.updateAvailable ? qsTr("Update available: Dafin %1").arg(Updates.latestVersion)
                                         : Updates.error.length > 0 ? qsTr("Couldn't check for updates")
                                         : Updates.lastChecked.getTime && !isNaN(Updates.lastChecked.getTime()) ? qsTr("Up to date")
                                         : qsTr("Not checked yet")

    SettingsRow {
        title: qsTr("Installed version")
        searchId: "updates-version"
        description: qsTr("Dafin %1").arg(Updates.currentVersion)
        keywords: "version installed current"
        query: page.query

        ThemedButton {
            variant: "ghost"
            text: qsTr("What's new")
            visible: Updates.canCheck
            tooltip: qsTr("What changed in this version")
            onClicked: Updates.loadWhatsNew()
        }
    }

    SettingsRow {
        title: page.statusText
        searchId: "updates-check"
        description: {
            if (Updates.error.length > 0)
                return Updates.error
            const parts = []
            if (Updates.updateAvailable)
                parts.push(qsTr("A newer Dafin is out. You have %1.").arg(Updates.currentVersion))
            else if (Updates.status.length > 0 && !Updates.checking)
                parts.push(Updates.status)
            if (Updates.lastChecked.getTime && !isNaN(Updates.lastChecked.getTime()))
                parts.push(qsTr("Last checked %1.").arg(Updates.lastChecked.toLocaleString(Qt.locale(), Locale.ShortFormat)))
            if (parts.length === 0)
                parts.push(qsTr("Looks on GitHub for a newer Dafin."))
            return parts.join(" ")
        }
        keywords: "update check now version release newer download install github up to date available"
        available: Updates.canCheck
        query: page.query

        ThemedButton {
            variant: "secondary"
            glyph: Theme.icons.refresh
            text: Updates.checking ? qsTr("Checking…") : qsTr("Check for updates")
            enabled: !Updates.checking && !Updates.downloading && !Updates.preparing
            onClicked: Updates.checkNow()
        }
    }

    // The release that was found: download it, then restart into it.
    SettingsRow {
        title: qsTr("New version")
        searchId: "updates-install"
        description: {
            switch (page.phase) {
            case "downloading":
                return qsTr("Downloading Dafin %1…").arg(Updates.latestVersion)
            case "preparing":
                return qsTr("Preparing the update…")
            case "failed":
                return Updates.error.length > 0
                        ? qsTr("%1 Press Retry to try again.").arg(Updates.error)
                        : qsTr("The update to Dafin %1 failed. Press Retry to try again.").arg(Updates.latestVersion)
            case "ready":
                return Updates.installScheduled
                        ? qsTr("Dafin %1 will install when you close Dafin.").arg(Updates.latestVersion)
                        : qsTr("Dafin %1 is downloaded. Restart Dafin to install it; you can save your work first.")
                              .arg(Updates.latestVersion)
            default:
                return Updates.canInstall
                        ? qsTr("Dafin %1: downloads the installer from GitHub and installs it when Dafin restarts.")
                              .arg(Updates.latestVersion)
                        : Updates.portable
                          ? qsTr("Dafin %1: this portable copy doesn't update itself. Download the new version from its release page.")
                                .arg(Updates.latestVersion)
                          : qsTr("Dafin %1: open the release page to download it.").arg(Updates.latestVersion)
            }
        }
        keywords: "update install download restart new version"
        available: Updates.canCheck && Updates.updateAvailable
        query: page.query

        Row {
            spacing: Theme.spacingSm

            ThemedButton {
                variant: "ghost"
                text: qsTr("Release notes")
                visible: Updates.releaseNotes.length > 0
                onClicked: ShellBridge.main.openUpdateDialog()
            }

            ThemedButton {
                variant: "primary"
                glyph: page.phase === "ready" || page.phase === "failed" ? Theme.icons.refresh : Theme.icons.download
                text: page.phase === "ready" ? qsTr("Restart and update now")
                      : page.phase === "failed" ? qsTr("Retry")
                      : page.phase === "downloading" ? qsTr("Downloading… %1%").arg(Math.round(Updates.progress * 100))
                      : page.phase === "preparing" ? qsTr("Preparing…")
                      : Updates.canInstall ? qsTr("Download and install")
                      : qsTr("Open download page")
                enabled: page.phase === "available" || page.phase === "ready" || page.phase === "failed"
                onClicked: {
                    if (page.phase === "failed")
                        Updates.retryUpdate()
                    else if (page.phase === "ready")
                        Updates.requestQuit()
                    else if (Updates.canInstall)
                        Updates.downloadAndInstall(true) // Dafin: installs on close; "Restart and update now" installs at once
                    else
                        Updates.openDownloadPage()
                }
            }
        }
    }

    SettingsRow {
        title: qsTr("Check automatically")
        searchId: "updates-automatic"
        description: Updates.enabled
                     ? qsTr("%1, Dafin looks for a newer version and lets you know.").arg(page.intervalLabel(Updates.intervalHours))
                     : qsTr("Off. Use Check for updates to look for a newer version.")
        keywords: "update automatic startup daily notify"
        available: Updates.canCheck
        query: page.query

        ThemedSwitch {
            checked: Updates.enabled
            onToggled: Updates.enabled = checked
        }
    }

    SettingsRow {
        id: intervalRow
        title: qsTr("How often to check")
        searchId: "updates-interval"
        description: page.intervalLabel(page.intervalStops[Math.round(intervalSlider.value)])
        keywords: "update frequency interval how often hours daily weekly monthly startup slider"
        available: Updates.canCheck
        query: page.query

        ThemedSlider {
            id: intervalSlider
            width: Theme.c.settingsRow.controlWidth
            label: qsTr("How often to check for updates")
            enabled: Updates.enabled
            from: 0
            to: page.intervalStops.length - 1
            stepSize: 1
            snapMode: Slider.SnapAlways
            value: page.stopFor(Updates.intervalHours)
            valueFormatter: function (v) { return page.intervalLabel(page.intervalStops[Math.round(v)]) }
            onMoved: Updates.intervalHours = page.intervalStops[Math.round(value)]
        }
    }

    SettingsRow {
        title: qsTr("Portable copy")
        searchId: "updates-portable"
        description: qsTr("This copy of Dafin was not installed, so it can tell you about a new version but doesn't install it. Install Dafin with its Setup installer to get updates automatically, or download new versions from the releases page.")
        keywords: "update portable zip download releases"
        available: Updates.portable
        query: page.query

        ThemedButton {
            variant: "secondary"
            glyph: Theme.icons.externalLink
            text: qsTr("Open releases page")
            visible: Updates.releasesUrl.length > 0
            onClicked: Qt.openUrlExternally(Updates.releasesUrl)
        }
    }

    // Dafin: the Flatpak gets new versions from the Dafin Flatpak repository, like any other
    // Flatpak app. FlatpakUpdates asks the Flatpak portal whether one is out and installs it on
    // Update; without the portal the row shows the flatpak update command to copy.
    SettingsRow {
        id: flatpakRow
        readonly property string flatpakState: FlatpakUpdates.state
        title: {
            switch (flatpakState) {
            case "available": return qsTr("A new version of Dafin is ready")
            case "updating": return qsTr("Updating Dafin… %1%").arg(Math.round(FlatpakUpdates.progress * 100))
            case "done": return qsTr("Update installed")
            case "failed": return qsTr("The update didn't install")
            default: return qsTr("Updates come through Flatpak")
            }
        }
        searchId: "updates-flatpak"
        description: {
            switch (flatpakState) {
            case "available":
                return qsTr("Press Update to install it through Flatpak.")
            case "updating":
                return qsTr("Flatpak is downloading and installing the new version.")
            case "done":
                return qsTr("Restart Dafin to use the new version. You can save your work first.")
            case "failed":
                return qsTr("%1 You can also run this in a terminal: %2").arg(FlatpakUpdates.error).arg(FlatpakUpdates.updateCommand)
            case "unsupported":
                return qsTr("Updates come through Flatpak (flatpak update). GNOME Software and KDE Discover install them too, or run: %1").arg(FlatpakUpdates.updateCommand)
            default:
                return qsTr("Updates come through Flatpak (flatpak update). Dafin tells you when a new version is ready; GNOME Software and KDE Discover install them too.")
            }
        }
        keywords: "update flatpak discover gnome software install restart"
        available: Updates.flatpak
        query: page.query

        Row {
            spacing: Theme.spacingSm

            ThemedButton {
                variant: "secondary"
                glyph: Theme.icons.copy
                text: qsTr("Copy command")
                visible: flatpakRow.flatpakState === "unsupported" || flatpakRow.flatpakState === "failed"
                onClicked: FlatpakUpdates.copyToClipboard(FlatpakUpdates.updateCommand)
            }

            ThemedButton {
                variant: "primary"
                glyph: flatpakRow.flatpakState === "done" ? Theme.icons.refresh : Theme.icons.download
                text: flatpakRow.flatpakState === "done" ? qsTr("Restart Dafin")
                      : flatpakRow.flatpakState === "failed" ? qsTr("Retry")
                      : qsTr("Update")
                visible: flatpakRow.flatpakState === "available" || flatpakRow.flatpakState === "updating"
                         || flatpakRow.flatpakState === "done" || flatpakRow.flatpakState === "failed"
                enabled: flatpakRow.flatpakState !== "updating"
                onClicked: {
                    if (flatpakRow.flatpakState === "done")
                        FlatpakUpdates.restart()
                    else
                        FlatpakUpdates.update()
                }
            }
        }
    }

    // Dafin: a Flatpak made by hand from the AppImage has no repository to update from, and the
    // AppImage updater can't replace it. Install Dafin's own Flatpak once instead.
    SettingsRow {
        title: qsTr("This copy can't update itself")
        searchId: "updates-converted"
        description: qsTr("This Dafin is a Flatpak made from the AppImage, so new versions can't reach it. Install Dafin's own Flatpak once (copy the commands and run them in a terminal), then every new version arrives through Flatpak updates, GNOME Software or KDE Discover. Your projects are not affected.")
        keywords: "update flatpak appimage converted install repository"
        available: FlatpakUpdates.converted
        query: page.query

        Row {
            spacing: Theme.spacingSm

            ThemedButton {
                variant: "ghost"
                glyph: Theme.icons.externalLink
                text: qsTr("Instructions")
                onClicked: Qt.openUrlExternally(FlatpakUpdates.instructionsUrl)
            }

            ThemedButton {
                variant: "primary"
                glyph: Theme.icons.copy
                text: qsTr("Copy commands")
                onClicked: FlatpakUpdates.copyToClipboard(FlatpakUpdates.installCommands)
            }
        }
    }

    SettingsRow {
        title: qsTr("No update check")
        searchId: "updates-unavailable"
        description: qsTr("This build of Dafin doesn't check for updates.")
        available: !Updates.canCheck && !Updates.flatpak
        query: page.query
    }
}
