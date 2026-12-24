#include <QtTest>

#include <QJsonArray>
#include <QJsonObject>

#include "app/online/updates/UpdateAsset.h"
#include "app/online/updates/UpdateSafety.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTemporaryFile>

class UpdateAssetTest : public QObject
{
    Q_OBJECT

private slots:
    void versionText();
    void windowsInstallerIgnoresPortableZip();
    void dafinWindowsInstaller();
    void macDiskImage();
    void linuxAppImageIgnoresZsync();
    void checksumFromSums();
    void rejectsNonGitHubUrl();
    void releaseUrlsFollowTheVersion();
    void installerFileName();
    void fileChecksumIsChecked();
    void installScriptsKeepThePreviousVersion();
    void noInstallDuringExport();
    void installScriptsReportTheirResult();
    void installWindowTextsAreQuoted();
    void installResultsReadAsMessages();
    void silentUpdateRelaunchIsNotElevated();
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    void linuxInstallRuns_data();
    void linuxInstallRuns();
    void linuxLauncherFallsBackWithoutAWindow();
#endif
};

void UpdateAssetTest::versionText()
{
    QCOMPARE(drift::parseVersionText("0.7.5"), QStringLiteral("0.7.5"));
    QCOMPARE(drift::parseVersionText("\"0.7.5\""), QStringLiteral("0.7.5"));
    QCOMPARE(drift::parseVersionText("v0.7.5"), QStringLiteral("0.7.5"));
    QCOMPARE(drift::parseVersionText("  V1.2.3\n"), QStringLiteral("1.2.3"));
    QVERIFY(drift::parseVersionText("latest").isEmpty());
    QVERIFY(drift::parseVersionText("0.7.5-rc1").isEmpty());
}

void UpdateAssetTest::windowsInstallerIgnoresPortableZip()
{
    const QJsonArray assets{
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-Portable-1.2.0-x64.zip")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-Portable-1.2.0-x64.zip")}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-Setup-1.2.0-x64.exe")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-Setup-1.2.0-x64.exe")},
                        {QStringLiteral("digest"),
                         QStringLiteral("sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef")},
                        {QStringLiteral("size"), 42}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-1.2.0-arm64.dmg")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-1.2.0-arm64.dmg")}}};

    const drift::ReleaseAsset asset = drift::selectReleaseAsset(assets, QStringLiteral("windows"),
                                                                QStringLiteral("x86_64"));
    QCOMPARE(asset.name, QStringLiteral("Drift-Setup-1.2.0-x64.exe"));
    QCOMPARE(asset.sha256,
             QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    QCOMPARE(asset.size, qint64(42));
    // An x64 installer is not offered to an arm64 machine.
    QVERIFY(drift::selectReleaseAsset(assets, QStringLiteral("windows"), QStringLiteral("arm64")).url.isEmpty());

    QJsonArray withArm = assets;
    withArm.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-Setup-1.2.0-arm64.exe")},
                               {QStringLiteral("browser_download_url"),
                                QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-Setup-1.2.0-arm64.exe")}});
    QCOMPARE(drift::selectReleaseAsset(withArm, QStringLiteral("windows"), QStringLiteral("arm64")).name,
             QStringLiteral("Drift-Setup-1.2.0-arm64.exe"));
    QCOMPARE(drift::selectReleaseAsset(withArm, QStringLiteral("windows"), QStringLiteral("x86_64")).name,
             QStringLiteral("Drift-Setup-1.2.0-x64.exe"));
}

// Dafin's release workflow uploads Dafin-Setup-<version>-x64.exe beside the portable zip.
void UpdateAssetTest::dafinWindowsInstaller()
{
    const QJsonArray assets{
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Dafin-Portable-1.0.1-x64.zip")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/laur23212/Dafin/releases/download/v1.0.1/Dafin-Portable-1.0.1-x64.zip")}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("SHA256SUMS")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/laur23212/Dafin/releases/download/v1.0.1/SHA256SUMS")}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Dafin-Setup-1.0.1-x64.exe")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/laur23212/Dafin/releases/download/v1.0.1/Dafin-Setup-1.0.1-x64.exe")},
                        {QStringLiteral("size"), 7}}};
    const drift::ReleaseAsset asset = drift::selectReleaseAsset(assets, QStringLiteral("windows"),
                                                                QStringLiteral("x86_64"));
    QCOMPARE(asset.name, QStringLiteral("Dafin-Setup-1.0.1-x64.exe"));
    QCOMPARE(asset.size, qint64(7));
    // No digest in the listing: the checker asks SHA256SUMS for it.
    QVERIFY(asset.sha256.isEmpty());
    const QString feed = QStringLiteral("https://api.github.com/repos/laur23212/Dafin/releases/latest");
    QCOMPARE(drift::releaseDownloadUrl(feed, QStringLiteral("1.0.1"), QStringLiteral("SHA256SUMS")),
             QStringLiteral("https://github.com/laur23212/Dafin/releases/download/v1.0.1/SHA256SUMS"));
    QCOMPARE(drift::releasePageUrl(feed, QStringLiteral("1.0.1")),
             QStringLiteral("https://github.com/laur23212/Dafin/releases/tag/v1.0.1"));
    QCOMPARE(drift::releasesPageUrl(feed), QStringLiteral("https://github.com/laur23212/Dafin/releases"));
    QVERIFY(drift::releasesPageUrl(QString()).isEmpty());
}

void UpdateAssetTest::macDiskImage()
{
    const QJsonArray assets{
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-Setup-1.2.0-x64.exe")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-Setup-1.2.0-x64.exe")}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-1.2.0-arm64.dmg")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-1.2.0-arm64.dmg")}}};

    const drift::ReleaseAsset asset = drift::selectReleaseAsset(assets, QStringLiteral("macos"),
                                                                QStringLiteral("arm64"));
    QCOMPARE(asset.name, QStringLiteral("Drift-1.2.0-arm64.dmg"));
}

void UpdateAssetTest::linuxAppImageIgnoresZsync()
{
    const QJsonArray assets{
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-1.2.0-x86_64.AppImage.zsync")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-1.2.0-x86_64.AppImage.zsync")}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-1.2.0-x86_64.AppImage")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-1.2.0-x86_64.AppImage")}}};

    const drift::ReleaseAsset asset = drift::selectReleaseAsset(assets, QStringLiteral("linux"),
                                                                QStringLiteral("x86_64"));
    QCOMPARE(asset.name, QStringLiteral("Drift-1.2.0-x86_64.AppImage"));
}

void UpdateAssetTest::checksumFromSums()
{
    const QByteArray sums =
            "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef  Drift-1.2.0-arm64.dmg\n"
            "ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789 *Drift-Setup-1.2.0-x64.exe\r\n";
    QCOMPARE(drift::sha256FromSums(sums, QStringLiteral("Drift-1.2.0-arm64.dmg")),
             QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    QCOMPARE(drift::sha256FromSums(sums, QStringLiteral("Drift-Setup-1.2.0-x64.exe")),
             QStringLiteral("abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"));
    QVERIFY(drift::sha256FromSums(sums, QStringLiteral("Drift-1.2.0-x86_64.AppImage")).isEmpty());
    QVERIFY(drift::sha256FromSums("not a listing", QStringLiteral("Drift-1.2.0-arm64.dmg")).isEmpty());
}

void UpdateAssetTest::rejectsNonGitHubUrl()
{
    const QJsonArray assets{
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-Setup-1.2.0-x64.exe")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("http://github.com/CutWire-Studios/Drift/releases/download/v1.2.0/Drift-Setup-1.2.0-x64.exe")}},
            QJsonObject{{QStringLiteral("name"), QStringLiteral("Drift-Setup-1.2.0-x64.exe")},
                        {QStringLiteral("browser_download_url"),
                         QStringLiteral("https://example.com/Drift-Setup-1.2.0-x64.exe")}}};
    QVERIFY(drift::selectReleaseAsset(assets, QStringLiteral("windows"), QStringLiteral("x86_64")).url.isEmpty());
}

void UpdateAssetTest::releaseUrlsFollowTheVersion()
{
    const QString feed = QStringLiteral(
            "https://api.github.com/repos/CutWire-Studios/Drift/releases/latest");
    QCOMPARE(drift::releaseTagApiUrl(feed, QStringLiteral("0.7.5")),
             QStringLiteral("https://api.github.com/repos/CutWire-Studios/Drift/releases/tags/v0.7.5"));
    QCOMPARE(drift::releasePageUrl(feed, QStringLiteral("0.7.5")),
             QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/tag/v0.7.5"));
    QCOMPARE(drift::releaseDownloadUrl(feed, QStringLiteral("0.7.5"),
                                       QStringLiteral("Drift-Setup-0.7.5-x64.exe")),
             QStringLiteral("https://github.com/CutWire-Studios/Drift/releases/download/v0.7.5/Drift-Setup-0.7.5-x64.exe"));
}

void UpdateAssetTest::installerFileName()
{
    QCOMPARE(drift::installerFileName(QStringLiteral("windows"), QStringLiteral("x86_64"),
                                      QStringLiteral("0.7.5")),
             QStringLiteral("Dafin-Setup-0.7.5-x64.exe"));
    QCOMPARE(drift::installerFileName(QStringLiteral("macos"), QStringLiteral("arm64"),
                                      QStringLiteral("0.7.5")),
             QStringLiteral("Drift-0.7.5-arm64.dmg"));
    QCOMPARE(drift::installerFileName(QStringLiteral("linux"), QStringLiteral("x86_64"),
                                      QStringLiteral("0.7.5")),
             QStringLiteral("Drift-0.7.5-x86_64.AppImage"));
    QCOMPARE(drift::installerFileName(QStringLiteral("linux"), QStringLiteral("arm64"),
                                      QStringLiteral("0.7.5")),
             QStringLiteral("Drift-0.7.5-aarch64.AppImage"));
    QCOMPARE(drift::installerFileName(QStringLiteral("windows"), QStringLiteral("arm64"),
                                      QStringLiteral("0.7.5")),
             QStringLiteral("Dafin-Setup-0.7.5-arm64.exe"));
    QCOMPARE(drift::installerFileName(QStringLiteral("macos"), QStringLiteral("x86_64"),
                                      QStringLiteral("0.7.5")),
             QStringLiteral("Drift-0.7.5-x86_64.dmg"));
}

void UpdateAssetTest::fileChecksumIsChecked()
{
    QTemporaryFile file;
    QVERIFY(file.open());
    file.write("installer bytes");
    file.flush();
    const QString good = QString::fromLatin1(
            QCryptographicHash::hash("installer bytes", QCryptographicHash::Sha256).toHex());
    QVERIFY(drift::fileMatchesSha256(file.fileName(), good));
    QVERIFY(drift::fileMatchesSha256(file.fileName(), good.toUpper()));
    QVERIFY(!drift::fileMatchesSha256(file.fileName(), QString(64, QLatin1Char('0'))));
    QVERIFY(!drift::fileMatchesSha256(file.fileName(), QString()));
    QVERIFY(!drift::fileMatchesSha256(file.fileName() + QStringLiteral(".missing"), good));
}

void UpdateAssetTest::installScriptsKeepThePreviousVersion()
{
    drift::InstallScriptArgs args;
    args.pid = QStringLiteral("4242");
    args.staged = QStringLiteral("'/c/new'");
    args.target = QStringLiteral("'/a/Dafin.AppImage'");
    args.temp = QStringLiteral("'/a/Dafin.AppImage.drift-update'");
    args.previous = QStringLiteral("'/a/Dafin.AppImage.previous'");
    args.installDir = QStringLiteral("'C:\\Dafin'");
    args.exe = QStringLiteral("'C:\\Dafin\\dafin.exe'");
    args.marker = QStringLiteral("'/c/started-ok'");
    args.result = QStringLiteral("'/c/install-result'");
    args.running = QStringLiteral("'/c/install-running'");
    args.relaunchRequest = QStringLiteral("'/c/relaunch'");

    // Install on close: the old version is kept, nothing is started or rolled back.
    args.relaunch = false;
    const QString quietLinux = drift::linuxInstallScript(args);
    QVERIFY(quietLinux.contains(QStringLiteral("cp -f '/a/Dafin.AppImage' '/a/Dafin.AppImage.previous'")));
    QVERIFY(quietLinux.contains(QStringLiteral("mv -f '/a/Dafin.AppImage.drift-update' '/a/Dafin.AppImage'")));
    // Nothing is started unless a Dafin opened meanwhile asked to be opened again.
    QVERIFY(!quietLinux.contains(QStringLiteral("while [ \"$waited\"")));
    QVERIFY(quietLinux.contains(QStringLiteral("if [ -f '/c/relaunch' ]; then\n  rm -f '/c/relaunch'\n  nohup")));
    const QString quietWindows = drift::windowsInstallScript(args);
    QVERIFY(quietWindows.contains(QStringLiteral("$copyArgs = '\"' + $installDir + '\" \"' + $previous + '\" /MIR")));
    // The installer never starts Dafin after an install on close; without the window, only a
    // Dafin opened meanwhile is started again.
    QVERIFY(!quietWindows.contains(QStringLiteral("/DRIFTUPDATE=1")));
    QVERIFY(quietWindows.contains(QStringLiteral("    Start-Process $exe\r\n")));
    QVERIFY(!quietWindows.contains(QStringLiteral("\r\nWatch-NewCopy\r\n")));

    // Restart and install: the new copy is watched and the old one restored if it dies.
    args.relaunch = true;
    const QString linuxScript = drift::linuxInstallScript(args);
    QVERIFY(linuxScript.contains(QStringLiteral("while [ \"$waited\" -lt 60 ]")));
    QVERIFY(linuxScript.contains(QStringLiteral("cp -f '/a/Dafin.AppImage.previous' '/a/Dafin.AppImage.drift-update'")));
    const QString windowsScript = drift::windowsInstallScript(args);
    // Only without the progress window does the installer start Dafin itself.
    QVERIFY(windowsScript.contains(QStringLiteral("if (-not $ui) { $setupArgs += '/DRIFTUPDATE=1' }")));
    QVERIFY(windowsScript.contains(QStringLiteral("$i -lt 60")));
    QVERIFY(windowsScript.contains(QStringLiteral("\r\nWatch-NewCopy\r\n")));
    for (const QString &text : {linuxScript, windowsScript, quietWindows})
        for (const char *placeholder : {"{PID}", "{STAGED}", "{TARGET}", "{TEMP}", "{PREVIOUS}",
                                        "{INSTALLDIR}", "{EXE}", "{MARKER}", "{TIMEOUT}", "{RESULT}",
                                        "{RUNNING}", "{RELAUNCHREQ}", "{TEXTS}", "{SILENTRELAUNCH}",
                                        "{NOWINDOWEND}"})
            QVERIFY(!text.contains(QLatin1String(placeholder)));
    // Dafin: with the progress window, Open Dafin starts the new copy (at the user's own level,
    // not as administrator like the installer) and it is watched the same way.
    for (const QString &text : {windowsScript, quietWindows}) {
        QVERIFY(text.contains(QStringLiteral("if (Wait-Choice) { Watch-NewCopy }")));
        QVERIFY(text.contains(QStringLiteral("Start-Process -FilePath $exe")));
        QVERIFY(text.contains(QStringLiteral("/LOG=\"' + $setupLog + '\"")));
        // Every line ends in CRLF: no bare LF left from the template.
        QVERIFY(!QString(text).replace(QStringLiteral("\r\n"), QString()).contains(QLatin1Char('\n')));
    }
}

void UpdateAssetTest::noInstallDuringExport()
{
    QVERIFY(drift::installAllowed(false));
    QVERIFY(!drift::installAllowed(true));
}

// Dafin: an install that did not take used to look exactly like "downloaded". Each helper now
// marks itself as running and leaves a result the next start reads.
void UpdateAssetTest::installScriptsReportTheirResult()
{
    drift::InstallScriptArgs args;
    args.pid = QStringLiteral("4242");
    args.staged = QStringLiteral("'/c/new'");
    args.target = QStringLiteral("'/a/Dafin.AppImage'");
    args.temp = QStringLiteral("'/a/Dafin.AppImage.drift-update'");
    args.previous = QStringLiteral("'/a/Dafin.AppImage.previous'");
    args.installDir = QStringLiteral("'C:\\Dafin'");
    args.exe = QStringLiteral("'C:\\Dafin\\dafin.exe'");
    args.marker = QStringLiteral("'/c/started-ok'");
    args.result = QStringLiteral("'/c/install-result'");
    args.running = QStringLiteral("'/c/install-running'");
    args.relaunchRequest = QStringLiteral("'/c/relaunch'");

    for (const bool relaunch : {false, true}) {
        args.relaunch = relaunch;
        // Not "linux": GNU C++ predefines that macro as 1.
        const QString linuxText = drift::linuxInstallScript(args);
        QVERIFY(linuxText.startsWith(QStringLiteral("#!/bin/sh\nrunning='/c/install-running'\necho $$ > \"$running\"\n")));
        QVERIFY(linuxText.contains(QStringLiteral("trap 'rm -f \"$running\"' EXIT")));
        QVERIFY(linuxText.contains(QStringLiteral("echo failed:copy > '/c/install-result'")));
        QVERIFY(linuxText.contains(QStringLiteral("echo ok > '/c/install-result'")));
        QCOMPARE(linuxText.contains(QStringLiteral("echo rolledback")), relaunch);

        const QString windows = drift::windowsInstallScript(args);
        QVERIFY(windows.contains(QStringLiteral("[System.IO.File]::WriteAllText($running, [string]$PID)")));
        QVERIFY(windows.contains(QStringLiteral("-Verb RunAs -PassThru -ErrorAction Stop")));
        QVERIFY(windows.contains(QStringLiteral("$native -eq 1223")));
        QVERIFY(windows.contains(QStringLiteral("Set-Result 'cancelled'")));
        QVERIFY(windows.contains(QStringLiteral("Set-Result ('failed:' + $code)")));
        QVERIFY(windows.contains(QStringLiteral("Set-Result 'ok'")));
        QVERIFY(windows.trimmed().endsWith(QStringLiteral(
                "} finally {\r\n    Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue\r\n"
                "    Remove-Item -LiteralPath $windowMarker -Force -ErrorAction SilentlyContinue\r\n}")));
        // Open Dafin in the window can start a copy that dies, so both kinds can roll back.
        QVERIFY(windows.contains(QStringLiteral("Set-Result 'rolledback'")));
    }
}

// Dafin: the Windows progress window's words go into the script as PowerShell strings. A
// typographic apostrophe (didn’t) ends such a string just like ', so both are doubled.
void UpdateAssetTest::installWindowTextsAreQuoted()
{
    const QString texts = drift::windowsInstallTexts(QStringLiteral("5.2.0"));
    QVERIFY(texts.startsWith(QStringLiteral("@{\n")));
    QVERIFY(texts.endsWith(QLatin1Char('}')));
    QVERIFY(texts.contains(QStringLiteral("    DoneTitle = 'Dafin 5.2.0 is ready'\n")));
    QVERIFY(texts.contains(QStringLiteral("    FailedTitle = 'The update didn\u2019\u2019t install'\n")));
    QVERIFY(texts.contains(QStringLiteral("{code}")));
    for (const char *key : {"Title", "Subtitle", "Closing", "Backup", "BackupDetail", "Permission",
                            "PermissionDetail", "Installing", "InstallingDetail", "DoneTitle", "Done",
                            "DoneDetail", "CancelledTitle", "Cancelled", "CancelledDetail", "FailedTitle",
                            "Failed", "FailedDetail", "FailedStartDetail", "Open", "Close", "Minimize"})
        QVERIFY2(texts.contains(QStringLiteral("    %1 = '").arg(QLatin1String(key))), key);

    // Every text the script reads is defined.
    drift::InstallScriptArgs args;
    args.version = QStringLiteral("5.2.0");
    const QString script = drift::windowsInstallScript(args);
    const QRegularExpression used(QStringLiteral("\\$text\\.([A-Za-z]+)"));
    for (auto it = used.globalMatch(script); it.hasNext();) {
        const QString key = it.next().captured(1);
        QVERIFY2(texts.contains(QStringLiteral("    %1 = '").arg(key)), qPrintable(key));
    }
}

void UpdateAssetTest::installResultsReadAsMessages()
{
    QVERIFY(drift::installResultMessage(QStringLiteral("ok\n")).isEmpty());
    QVERIFY(drift::installResultMessage(QStringLiteral("cancelled")).contains(QStringLiteral("permission")));
    QVERIFY(drift::installResultMessage(QStringLiteral("failed:5")).contains(QStringLiteral("code 5")));
    QVERIFY(drift::installResultMessage(QStringLiteral("rolledback")).contains(QStringLiteral("previous one")));
    // No result: the helper never reached the end. Still a message, never "fine".
    QVERIFY(!drift::installResultMessage(QString()).isEmpty());
}

// Dafin: the in-app update runs the installer as administrator, and a Dafin started straight from
// it ran as administrator too, so Windows blocked every drag and drop from File Explorer into it.
// The relaunch after a silent update has to go through explorer.exe (the user's own shell).
void UpdateAssetTest::silentUpdateRelaunchIsNotElevated()
{
    QFile iss(QStringLiteral(DAFIN_SOURCE_DIR "/installer/windows/Drift.iss"));
    QVERIFY2(iss.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(iss.fileName()));
    QStringList relaunchLines;
    const QStringList lines = QString::fromUtf8(iss.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (!line.trimmed().startsWith(QLatin1Char(';'))
                && line.contains(QLatin1String("Check: LaunchAfterSilentUpdate")))
            relaunchLines << line;
    }
    QCOMPARE(relaunchLines.size(), 1);
    const QString line = relaunchLines.first();
    QVERIFY2(line.startsWith(QLatin1String("Filename: \"{win}\\explorer.exe\";")), qPrintable(line));
    QVERIFY2(line.contains(QLatin1String("Parameters: \"\"\"{app}\\{#MyAppExeName}\"\"\"")), qPrintable(line));
    QVERIFY(!line.contains(QLatin1String("runascurrentuser")));
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
namespace {

QString quoted(const QString &path)
{
    return QLatin1Char('\'') + QString(path).replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
}

QString contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// A stand-in AppImage: logs its name, then says it started or dies at once.
void writeApp(const QString &path, const QString &name, bool starts, const QString &log, const QString &marker)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QStringLiteral("#!/bin/sh\n[ \"$1\" = --install-update-window ] && exit 1\necho %1 >> %2\n%3\n")
                       .arg(name, quoted(log), starts ? QStringLiteral("echo 1 > ") + quoted(marker)
                                                      : QStringLiteral("exit 1"))
                       .toUtf8());
    file.close();
    QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
}

struct LinuxInstall
{
    QTemporaryDir dir;
    // An apostrophe and a space, as in a real home folder.
    QString target = dir.filePath(QStringLiteral("it's Dafin.AppImage"));
    QString staged = dir.filePath(QStringLiteral("staged"));
    QString log = dir.filePath(QStringLiteral("log"));
    QString marker = dir.filePath(QStringLiteral("started-ok"));
    QString result = dir.filePath(QStringLiteral("result"));
    QString step = dir.filePath(QStringLiteral("step"));
    QString script = dir.filePath(QStringLiteral("install.sh"));
    drift::InstallScriptArgs args;

    explicit LinuxInstall(bool newStarts)
    {
        writeApp(target, QStringLiteral("old"), true, log, marker);
        writeApp(staged, QStringLiteral("new"), newStarts, log, marker);
        args.pid = QStringLiteral("999999999"); // no such process: Dafin has closed
        args.staged = quoted(staged);
        args.target = quoted(target);
        args.temp = quoted(target + QStringLiteral(".drift-update"));
        args.previous = quoted(target + QStringLiteral(".previous"));
        args.marker = quoted(marker);
        args.result = quoted(result);
        args.running = quoted(dir.filePath(QStringLiteral("running")));
        args.relaunchRequest = quoted(dir.filePath(QStringLiteral("relaunch")));
        args.step = quoted(step);
    }

    void writeScript()
    {
        QFile file(script);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(drift::linuxInstallScript(args).toUtf8());
    }
};

} // namespace

// Runs the script itself, with shell scripts standing in for the two AppImages.
void UpdateAssetTest::linuxInstallRuns_data()
{
    QTest::addColumn<bool>("window");
    QTest::addColumn<bool>("relaunch");
    QTest::addColumn<bool>("newStarts");
    QTest::addColumn<QByteArray>("answer");
    QTest::addColumn<QString>("installed");
    QTest::addColumn<QString>("started");
    QTest::addColumn<QString>("result");
    const QString oldApp = QStringLiteral("old"), newApp = QStringLiteral("new");
    const QString ok = QStringLiteral("ok"), back = QStringLiteral("rolledback");
    QTest::newRow("no window, restart") << false << true << true << QByteArray() << newApp << newApp << ok;
    QTest::newRow("no window, on close") << false << false << true << QByteArray() << newApp << QString() << ok;
    QTest::newRow("no window, new one dies") << false << true << false << QByteArray() << oldApp << "new old" << back;
    QTest::newRow("open") << true << false << true << QByteArray("open\n") << newApp << newApp << ok;
    QTest::newRow("close") << true << true << true << QByteArray("close\n") << newApp << QString() << ok;
    QTest::newRow("open, new one dies") << true << true << false << QByteArray("open\n") << oldApp << "new old" << back;
    QTest::newRow("window gone, restart") << true << true << true << QByteArray() << newApp << newApp << ok;
    QTest::newRow("window gone, on close") << true << false << true << QByteArray() << newApp << QString() << ok;
}

void UpdateAssetTest::linuxInstallRuns()
{
    QFETCH(bool, window);
    QFETCH(bool, relaunch);
    QFETCH(bool, newStarts);
    QFETCH(QByteArray, answer);
    QFETCH(QString, installed);
    QFETCH(QString, started);
    QFETCH(QString, result);

    LinuxInstall install(newStarts);
    install.args.window = window;
    install.args.relaunch = relaunch;
    install.writeScript();
    QProcess sh;
    sh.start(QStringLiteral("/bin/sh"), {install.script});
    QVERIFY(sh.waitForStarted());
    sh.write(answer);
    sh.closeWriteChannel();
    QVERIFY(sh.waitForFinished(20000));
    QCOMPARE(sh.exitCode(), 0);

    // A restored copy is started without waiting for it.
    QTRY_COMPARE(contents(install.log).simplified(), started);
    QVERIFY(contents(install.target).contains(QStringLiteral("echo %1 >>").arg(installed)));
    QVERIFY(QFileInfo(install.target).isExecutable());
    QVERIFY(contents(install.target + QStringLiteral(".previous")).contains(QStringLiteral("echo old >>")));
    QCOMPARE(contents(install.result).trimmed(), result);
    QCOMPARE(contents(install.step).trimmed(), window ? QStringLiteral("done") : QString());
    QVERIFY(!QFile::exists(install.staged));
    QVERIFY(!QFile::exists(install.dir.filePath(QStringLiteral("running"))));
}

// The window cannot open (here the installed copy refuses): the update installs all the same.
void UpdateAssetTest::linuxLauncherFallsBackWithoutAWindow()
{
    LinuxInstall install(true);
    install.args.relaunch = true;
    install.writeScript();
    const QString launcher = install.dir.filePath(QStringLiteral("launcher.sh"));
    QFile file(launcher);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(drift::linuxInstallLauncher(install.args.target, quoted(install.dir.filePath(QStringLiteral("job"))),
                                           quoted(install.dir.filePath(QStringLiteral("window-started"))),
                                           install.args.running, quoted(install.script))
                       .toUtf8());
    file.close();
    QCOMPARE(QProcess::execute(QStringLiteral("/bin/sh"), {launcher}), 0);
    QCOMPARE(contents(install.log).simplified(), QStringLiteral("new"));
    QCOMPARE(contents(install.result).trimmed(), QStringLiteral("ok"));
}
#endif

QTEST_GUILESS_MAIN(UpdateAssetTest)
#include "tst_updateasset.moc"
