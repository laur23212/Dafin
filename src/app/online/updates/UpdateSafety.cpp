#include "UpdateSafety.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>

namespace drift {

bool fileMatchesSha256(const QString &path, const QString &expectedHex)
{
    const QString expected = expectedHex.trimmed().toLower();
    if (expected.isEmpty())
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return false;
    return QString::fromLatin1(hash.result().toHex()) == expected;
}

bool installAllowed(bool exportRunning)
{
    return !exportRunning;
}

namespace {

QString fill(QString text, const InstallScriptArgs &args)
{
    text.replace(QStringLiteral("{PID}"), args.pid);
    text.replace(QStringLiteral("{STAGED}"), args.staged);
    text.replace(QStringLiteral("{TARGET}"), args.target);
    text.replace(QStringLiteral("{TEMP}"), args.temp);
    text.replace(QStringLiteral("{PREVIOUS}"), args.previous);
    text.replace(QStringLiteral("{INSTALLDIR}"), args.installDir);
    text.replace(QStringLiteral("{EXE}"), args.exe);
    text.replace(QStringLiteral("{MARKER}"), args.marker);
    // Quoted empty strings when unset: valid in both shells, and they name no file.
    const QString none = QStringLiteral("''");
    text.replace(QStringLiteral("{RESULT}"), args.result.isEmpty() ? none : args.result);
    text.replace(QStringLiteral("{RUNNING}"), args.running.isEmpty() ? none : args.running);
    text.replace(QStringLiteral("{RELAUNCHREQ}"), args.relaunchRequest.isEmpty() ? none : args.relaunchRequest);
    text.replace(QStringLiteral("{TIMEOUT}"), QString::number(kStartedOkTimeoutSeconds));
    return text;
}

} // namespace

QString linuxInstallScript(const InstallScriptArgs &args)
{
    // Copied next to the target first so the final mv is a rename on one filesystem: a launcher
    // that starts the app mid-update gets the old file or the new one, never half of either.
    QString body = QStringLiteral(
            "#!/bin/sh\n"
            "running={RUNNING}\n"
            "echo $$ > \"$running\"\n"
            "trap 'rm -f \"$running\"' EXIT\n"
            "rm -f {RESULT}\n"
            "while kill -0 {PID} 2>/dev/null; do\n"
            "  sleep 0.4\n"
            "done\n"
            "if [ -f {TARGET} ]; then cp -f {TARGET} {PREVIOUS} || rm -f {PREVIOUS}; fi\n"
            "if ! { cp -f {STAGED} {TEMP} && chmod 755 {TEMP} && mv -f {TEMP} {TARGET}; }; then\n"
            "  rm -f {TEMP}\n"
            "  echo failed:copy > {RESULT}\n"
            "  exit 1\n"
            "fi\n"
            "echo ok > {RESULT}\n"
            "rm -f \"$running\"\n"
            "rm -f {STAGED}\n");
    if (args.relaunch) {
        body += QStringLiteral(
                "rm -f {RELAUNCHREQ}\n"
                "rm -f {MARKER}\n"
                "nohup {TARGET} >/dev/null 2>&1 &\n"
                "newpid=$!\n"
                "waited=0\n"
                "while [ \"$waited\" -lt {TIMEOUT} ]; do\n"
                "  [ -f {MARKER} ] && exit 0\n"
                "  kill -0 \"$newpid\" 2>/dev/null || break\n"
                "  sleep 1\n"
                "  waited=$((waited + 1))\n"
                "done\n"
                "[ -f {MARKER} ] && exit 0\n"
                "# Still running but slow to say so: leave it. Only a copy that died is rolled back.\n"
                "if kill -0 \"$newpid\" 2>/dev/null; then exit 0; fi\n"
                "if [ -f {PREVIOUS} ]; then\n"
                "  if cp -f {PREVIOUS} {TEMP} && chmod 755 {TEMP} && mv -f {TEMP} {TARGET}; then\n"
                "    echo rolledback > {RESULT}\n"
                "    nohup {TARGET} >/dev/null 2>&1 &\n"
                "  else\n"
                "    rm -f {TEMP}\n"
                "  fi\n"
                "fi\n");
    } else {
        // Install on close: Dafin stays closed, unless it was opened while this ran (it then
        // asked to be opened again once the update is in place).
        body += QStringLiteral(
                "if [ -f {RELAUNCHREQ} ]; then\n"
                "  rm -f {RELAUNCHREQ}\n"
                "  nohup {TARGET} >/dev/null 2>&1 &\n"
                "fi\n");
    }
    return fill(body, args);
}

QString windowsInstallScript(const InstallScriptArgs &args)
{
    // /DRIFTUPDATE=1 is what makes a silent install launch the app again, so the relaunch case
    // passes it and an install on close leaves the app closed. -Verb RunAs is the UAC prompt.
    // Dafin: everything after the first line runs inside try/finally, so the running marker goes
    // whatever happens, and each way out writes a result the next start reads.
    QString body = QStringLiteral(
            "$processId = {PID}\r\n"
            "$installer = {STAGED}\r\n"
            "$installDir = {INSTALLDIR}\r\n"
            "$previous = {PREVIOUS}\r\n"
            "$exe = {EXE}\r\n"
            "$marker = {MARKER}\r\n"
            "$result = {RESULT}\r\n"
            "$running = {RUNNING}\r\n"
            "$relaunchRequest = {RELAUNCHREQ}\r\n"
            "$procName = [System.IO.Path]::GetFileNameWithoutExtension($exe)\r\n"
            "function Set-Result([string]$text) {\r\n"
            "    try { [System.IO.File]::WriteAllText($result, $text) } catch {}\r\n"
            "}\r\n"
            "try { [System.IO.File]::WriteAllText($running, [string]$PID) } catch {}\r\n"
            "try {\r\n"
            "Remove-Item -LiteralPath $result -Force -ErrorAction SilentlyContinue\r\n"
            "while (Get-Process -Id $processId -ErrorAction SilentlyContinue) {\r\n"
            "    Start-Sleep -Milliseconds 400\r\n"
            "}\r\n"
            "# Keep the version being replaced, so a copy that will not start can be put back.\r\n"
            "try {\r\n"
            "    & robocopy.exe $installDir $previous /MIR /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null\r\n"
            "} catch {}\r\n"
            "Remove-Item -LiteralPath $marker -Force -ErrorAction SilentlyContinue\r\n"
            "$code = 0\r\n"
            "try {\r\n"
            "    $setup = Start-Process -FilePath $installer -ArgumentList "
            "'/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART'");
    if (args.relaunch)
        body += QStringLiteral(",'/DRIFTUPDATE=1'");
    body += QStringLiteral(
            " -Verb RunAs -PassThru -ErrorAction Stop\r\n"
            "    $null = $setup.Handle\r\n"
            "    $setup.WaitForExit()\r\n"
            "    if ($setup.ExitCode -ne $null) { $code = $setup.ExitCode }\r\n"
            "} catch {\r\n"
            "    # 1223: the Windows permission prompt was declined.\r\n"
            "    $native = 0\r\n"
            "    if ($_.Exception.InnerException -is [System.ComponentModel.Win32Exception]) {\r\n"
            "        $native = $_.Exception.InnerException.NativeErrorCode\r\n"
            "    }\r\n"
            "    if ($native -eq 1223 -or $_.Exception.Message -match 'cancel') { Set-Result 'cancelled' }\r\n"
            "    else { Set-Result 'failed:start' }\r\n"
            "    exit 1\r\n"
            "}\r\n"
            "if ($code -ne 0) {\r\n"
            "    Set-Result ('failed:' + $code)\r\n"
            "    exit 1\r\n"
            "}\r\n"
            "Set-Result 'ok'\r\n"
            "# Installed: the copy started from here on is the new one, not a start to hold back.\r\n"
            "Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue\r\n"
            "Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue\r\n");
    if (args.relaunch) {
        body += QStringLiteral(
                "Remove-Item -LiteralPath $relaunchRequest -Force -ErrorAction SilentlyContinue\r\n"
                "$seen = $false\r\n"
                "for ($i = 0; $i -lt {TIMEOUT}; $i++) {\r\n"
                "    if (Test-Path -LiteralPath $marker) { exit 0 }\r\n"
                "    if (Get-Process -Name $procName -ErrorAction SilentlyContinue) { $seen = $true }\r\n"
                "    elseif ($seen) { break }\r\n"
                "    Start-Sleep -Seconds 1\r\n"
                "}\r\n"
                "if (Test-Path -LiteralPath $marker) { exit 0 }\r\n"
                "# Still running but slow to say so: leave it. Only a copy that is gone is rolled back.\r\n"
                "if (Get-Process -Name $procName -ErrorAction SilentlyContinue) { exit 0 }\r\n"
                "if (Test-Path -LiteralPath $previous) {\r\n"
                "    try {\r\n"
                "        $copyArgs = '\"' + $previous + '\" \"' + $installDir + '\" /MIR /R:1 /W:1 /NFL /NDL /NJH /NJS /NP'\r\n"
                "        Start-Process -FilePath robocopy.exe -ArgumentList $copyArgs -Verb RunAs -Wait -WindowStyle Hidden -ErrorAction Stop\r\n"
                "        Set-Result 'rolledback'\r\n"
                "        Start-Process -FilePath $exe\r\n"
                "    } catch {}\r\n"
                "}\r\n");
    } else {
        // Install on close: Dafin stays closed, unless it was opened while this ran.
        body += QStringLiteral(
                "if (Test-Path -LiteralPath $relaunchRequest) {\r\n"
                "    Remove-Item -LiteralPath $relaunchRequest -Force -ErrorAction SilentlyContinue\r\n"
                "    Start-Process $exe\r\n"
                "}\r\n");
    }
    body += QStringLiteral(
            "} finally {\r\n"
            "    Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue\r\n"
            "}\r\n");
    return fill(body, args);
}

QString installResultMessage(const QString &result)
{
    const QString r = result.trimmed();
    const auto tr = [](const char *text) { return QCoreApplication::translate("UpdateChecker", text); };
    if (r == QLatin1String("ok"))
        return {};
    if (r == QLatin1String("cancelled"))
        return tr("The update didn’t install: the Windows permission prompt was declined or closed.");
    if (r == QLatin1String("rolledback"))
        return tr("The new version didn’t start, so the previous one was put back.");
    if (r == QLatin1String("failed:copy"))
        return tr("The update didn’t install: the new file couldn’t be copied into place.");
    if (r == QLatin1String("failed:start"))
        return tr("The update didn’t install: the installer couldn’t be started.");
    if (r.startsWith(QLatin1String("failed:")))
        return tr("The update didn’t install: the installer stopped with code %1.").arg(r.mid(7));
    return tr("The update didn’t finish installing.");
}

} // namespace drift
