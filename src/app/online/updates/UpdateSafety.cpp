#include "UpdateSafety.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QList>
#include <QPair>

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
    text.replace(QStringLiteral("{STEP}"), args.step.isEmpty() ? none : args.step);
    text.replace(QStringLiteral("{TIMEOUT}"), QString::number(kStartedOkTimeoutSeconds));
    return text;
}

} // namespace

QString linuxInstallScript(const InstallScriptArgs &args)
{
    // Tells the progress window where the install is; nothing without one.
    const auto step = [&args](const char *name) {
        return args.window ? QStringLiteral("echo %1 > {STEP}\n").arg(QLatin1String(name)) : QString();
    };
    // Copied next to the target first so the final mv is a rename on one filesystem: a launcher
    // that starts the app mid-update gets the old file or the new one, never half of either.
    QString body = QStringLiteral(
            "#!/bin/sh\n"
            "running={RUNNING}\n"
            "echo $$ > \"$running\"\n"
            "trap 'rm -f \"$running\"' EXIT\n"
            "rm -f {RESULT}\n")
        + step("closing")
        + QStringLiteral(
            "while kill -0 {PID} 2>/dev/null; do\n"
            "  sleep 0.4\n"
            "done\n")
        + step("backup")
        + QStringLiteral(
            "if [ -f {TARGET} ]; then cp -f {TARGET} {PREVIOUS} || rm -f {PREVIOUS}; fi\n")
        + step("install")
        + QStringLiteral(
            "if ! { cp -f {STAGED} {TEMP} && chmod 755 {TEMP} && mv -f {TEMP} {TARGET}; }; then\n"
            "  rm -f {TEMP}\n"
            "  echo failed:copy > {RESULT}\n");
    if (args.window) {
        // The window says so and offers the version that is still there.
        body += QStringLiteral(
                "  rm -f \"$running\"\n"
                "  echo failed > {STEP}\n"
                "  if read -r choice && [ \"$choice\" = open ]; then\n"
                "    nohup {TARGET} >/dev/null 2>&1 </dev/null &\n"
                "  fi\n");
    }
    body += QStringLiteral(
            "  exit 1\n"
            "fi\n"
            "echo ok > {RESULT}\n"
            "rm -f \"$running\"\n"
            "rm -f {STAGED}\n");
    if (args.window) {
        // As on Windows, Dafin opens when the user presses Open Dafin. A window that is gone
        // without an answer leaves what was asked for before the install.
        body += QStringLiteral("rm -f {RELAUNCHREQ} {MARKER}\n") + step("done")
            + QStringLiteral("read -r choice || choice=%1\n"
                             "[ \"$choice\" = open ] || exit 0\n")
                  .arg(args.relaunch ? QStringLiteral("open") : QStringLiteral("close"));
    }
    if (args.relaunch || args.window) {
        body += QStringLiteral(
                "rm -f {RELAUNCHREQ}\n"
                "rm -f {MARKER}\n"
                "nohup {TARGET} >/dev/null 2>&1 </dev/null &\n"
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
                "    nohup {TARGET} >/dev/null 2>&1 </dev/null &\n"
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

QString linuxInstallLauncher(const QString &target, const QString &job, const QString &started,
                             const QString &running, const QString &plainScript)
{
    // The running marker is written here too: the window takes a moment to start, and a Dafin
    // opened in that moment has to know an install is under way.
    return QStringLiteral("#!/bin/sh\n"
                          "echo $$ > %1\n"
                          "rm -f %2\n").arg(running, started)
        + QStringLiteral("%1 --install-update-window %2 >/dev/null 2>&1 </dev/null\n").arg(target, job)
        + QStringLiteral("[ -f %1 ] || exec /bin/sh %2\n"
                         "rm -f %1\n").arg(started, plainScript);
}

QStringList appImageEnvironment()
{
    return {QStringLiteral("APPIMAGE"), QStringLiteral("APPDIR"), QStringLiteral("ARGV0"), QStringLiteral("OWD"),
            QStringLiteral("LD_LIBRARY_PATH"), QStringLiteral("QT_PLUGIN_PATH"), QStringLiteral("QML2_IMPORT_PATH"),
            QStringLiteral("QML_IMPORT_PATH"), QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH")};
}

namespace {

// The whole helper; its {PLACEHOLDERS} are filled by windowsInstallScript(). Several literals,
// since MSVC refuses a single one over 16 KB.
const char kWindowsHelper[] =
        R"PS($processId = {PID}
$installer = {STAGED}
$installDir = {INSTALLDIR}
$previous = {PREVIOUS}
$exe = {EXE}
$marker = {MARKER}
$result = {RESULT}
$running = {RUNNING}
$relaunchRequest = {RELAUNCHREQ}
$text = {TEXTS}
$procName = [System.IO.Path]::GetFileNameWithoutExtension($exe)
$work = $env:TEMP
try { if ($running) { $work = [System.IO.Path]::GetDirectoryName($running) } } catch {}
# Holds this helper's pid while its window is up: a Dafin opened meanwhile brings the window
# forward instead of asking whether to wait (UpdateChecker::continueWhileInstalling).
$windowMarker = Join-Path $work 'install-window'
$logo = Join-Path $work 'install-logo.png'
$copyLog = Join-Path $work 'install-copy.log'
$setupLog = Join-Path $work 'install-setup.log'
function Set-Result([string]$value) {
    try { [System.IO.File]::WriteAllText($result, $value) } catch {}
}
try { [System.IO.File]::WriteAllText($running, [string]$PID) } catch {}
try {
Remove-Item -LiteralPath $result -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $windowMarker -Force -ErrorAction SilentlyContinue

# ---- The window -------------------------------------------------------------------------------
# Dafin: a progress bar while the update installs, fireworks and Open Dafin when it is done. If
# the window cannot be made (no WPF, a locked-down machine), everything below still runs without
# it, exactly as before: $ui stays $null and Pump only sleeps.
$ui = $null
$state = @{
    From = 0.0; To = 0.04; Expect = 3.0; Fraction = 0.0; Target = 0.0; Shown = 0.0
    Clock = [System.Diagnostics.Stopwatch]::StartNew()
    Frame = [System.Diagnostics.Stopwatch]::StartNew(); Last = 0.0
    Finished = $false; Action = $null
    Rockets = New-Object System.Collections.ArrayList
    Sparks = New-Object System.Collections.ArrayList
    Pending = New-Object System.Collections.ArrayList
    Random = New-Object System.Random
}

function Bring-Forward {
    if (-not $ui) { return }
    try {
        $w = $ui.Window
        if ($w.WindowState -eq 'Minimized') { $w.WindowState = 'Normal' }
        $w.Topmost = $true
        $null = $w.Activate()
        $w.Topmost = $false
    } catch {}
}

# Runs the window for a while (animation, clicks), or only waits when there is no window.
function Pump([int]$milliseconds) {
    if (-not $ui) { Start-Sleep -Milliseconds $milliseconds; return }
    if (Test-Path -LiteralPath $relaunchRequest) {
        # Dafin was opened while this works: show where the update is instead.
        Remove-Item -LiteralPath $relaunchRequest -Force -ErrorAction SilentlyContinue
        Bring-Forward
    }
    $frame = New-Object System.Windows.Threading.DispatcherFrame
    $timer = New-Object System.Windows.Threading.DispatcherTimer
    $timer.Interval = [System.TimeSpan]::FromMilliseconds($milliseconds)
    $timer.Tag = $frame
    $timer.Add_Tick({ param($s, $e) $s.Stop(); $s.Tag.Continue = $false })
    $timer.Start()
    [System.Windows.Threading.Dispatcher]::PushFrame($frame)
}

# One stretch of the bar: from..to, expected to take about `seconds`. Real progress (Set-Fraction)
# moves it when there is some; otherwise it creeps on its own so it never looks stuck, and stops
# short of the end until the step is really over.
function Set-Step([double]$from, [double]$to, [double]$seconds, [string]$status, [string]$detail) {
    $state.From = $from; $state.To = $to; $state.Expect = [Math]::Max(1.0, $seconds); $state.Fraction = 0.0
    $state.Clock = [System.Diagnostics.Stopwatch]::StartNew()
    if ($state.Target -lt $from) { $state.Target = $from }
    if ($ui) {
        $ui.Status.Text = $status
        $ui.Detail.Text = $detail
    }
}

function Set-Fraction([double]$fraction) {
    if ($fraction -gt 1) { $fraction = 1 }
    if ($fraction -gt $state.Fraction) { $state.Fraction = $fraction }
    $creep = 0.92 * (1 - [Math]::Exp(-$state.Clock.Elapsed.TotalSeconds / $state.Expect))
    $p = [Math]::Max([Math]::Min($state.Fraction, 0.98), $creep)
    $target = $state.From + ($state.To - $state.From) * $p
    if ($target -gt $state.Target) { $state.Target = $target }
}

# Counts how often `Pattern` appears in a log another process is still writing (robocopy's file
# list, the installer's "Dest filename:" lines), reading only what was added since last time.
function Read-Log($watch) {
    try {
        if (-not (Test-Path -LiteralPath $watch.Path)) { return }
        $fs = [System.IO.File]::Open($watch.Path, 'Open', 'Read', 'ReadWrite, Delete')
        try {
            $length = $fs.Length
            if ($length -le $watch.Offset) { return }
            $null = $fs.Seek($watch.Offset, 'Begin')
            $buffer = New-Object byte[] ([int][Math]::Min(4194304, $length - $watch.Offset))
            $read = $fs.Read($buffer, 0, $buffer.Length)
            $watch.Offset += $read
            $chunk = $watch.Carry + [System.Text.Encoding]::GetEncoding(28591).GetString($buffer, 0, $read)
            $found = [regex]::Matches($chunk, $watch.Pattern)
            $watch.Count += $found.Count
            $keep = [Math]::Max(0, $chunk.Length - 64)
            if ($found.Count -gt 0) {
                $end = $found[$found.Count - 1].Index + $found[$found.Count - 1].Length
                if ($end -gt $keep) { $keep = $end }
            }
            $watch.Carry = $chunk.Substring($keep)
        } finally { $fs.Dispose() }
    } catch {}
}

function New-Spark([double]$x, [double]$y, [double]$vx, [double]$vy, [double]$life, [double]$size, $brush, [double]$drag, [double]$gravity) {
    $dot = New-Object System.Windows.Shapes.Ellipse
    $dot.Width = $size; $dot.Height = $size; $dot.Fill = $brush
    [System.Windows.Controls.Canvas]::SetLeft($dot, $x - $size / 2)
    [System.Windows.Controls.Canvas]::SetTop($dot, $y - $size / 2)
    $null = $ui.Sky.Children.Add($dot)
    $null = $state.Sparks.Add(@{ El = $dot; X = $x; Y = $y; VX = $vx; VY = $vy; Life = $life; Max = $life; Size = $size; Drag = $drag; G = $gravity; Grow = 0.0 })
}

function Burst($rocket) {
    $r = $state.Random
    $glow = New-Object System.Windows.Shapes.Ellipse
    $glow.Width = 18; $glow.Height = 18; $glow.Fill = $state.Flash
    [System.Windows.Controls.Canvas]::SetLeft($glow, $rocket.X - 9)
    [System.Windows.Controls.Canvas]::SetTop($glow, $rocket.Y - 9)
    $null = $ui.Sky.Children.Add($glow)
    $null = $state.Sparks.Add(@{ El = $glow; X = $rocket.X; Y = $rocket.Y; VX = 0.0; VY = 0.0; Life = 0.3; Max = 0.3; Size = 18.0; Drag = 0.0; G = 0.0; Grow = 220.0 })
    $count = 28 + $r.Next(8)
    $speed = 95 + $r.Next(55)
    for ($i = 0; $i -lt $count; $i++) {
        $angle = 2 * [Math]::PI * $i / $count + ($r.NextDouble() - 0.5) * 0.25
        $v = $speed * (0.75 + $r.NextDouble() * 0.35)
        $brush = $rocket.Brush
        if ($r.Next(5) -eq 0) { $brush = $state.Brushes[$r.Next($state.Brushes.Count)] }
        New-Spark $rocket.X $rocket.Y ([Math]::Cos($angle) * $v) ([Math]::Sin($angle) * $v) (1.0 + $r.NextDouble() * 0.7) (2.6 + $r.NextDouble() * 1.6) $brush 1.5 95
    }
}

function Start-Fireworks {
    $r = $state.Random
    $width = $ui.Sky.ActualWidth; $height = $ui.Sky.ActualHeight
    if ($width -lt 50) { $width = 468 }
    if ($height -lt 50) { $height = 320 }
    $now = $state.Frame.Elapsed.TotalSeconds
    $times = 0.0, 0.3, 0.62, 0.95, 1.25, 1.6, 1.95, 2.4
    $lane = 0
    foreach ($t in $times) {
        # Spread across the width in a shuffled order so neighbours do not burst together.
        $slot = (($lane * 5) % $times.Count + $r.NextDouble()) / $times.Count
        $lane++
        $null = $state.Pending.Add(@{
            At = $now + $t + $r.NextDouble() * 0.12
            X = $width * (0.12 + 0.76 * $slot)
            Top = $height * (0.12 + $r.NextDouble() * 0.26)
            Bottom = $height + 4
            Brush = $state.Brushes[$r.Next($state.Brushes.Count)]
        })
    }
}

# Every frame: the bar eases toward its target, rockets climb, sparks fall and fade.
function Step-Frame {
    try {
        $now = $state.Frame.Elapsed.TotalSeconds
        $dt = $now - $state.Last
        $state.Last = $now
        if ($dt -gt 0.05) { $dt = 0.05 }
        if ($dt -le 0) { return }

        if ($state.Shown -lt $state.Target) {
            $state.Shown += ($state.Target - $state.Shown) * [Math]::Min(1.0, $dt * 5)
            if ($state.Target - $state.Shown -lt 0.0005) { $state.Shown = $state.Target }
            $ui.Fill.Width = [Math]::Max(0.0, $ui.Track.ActualWidth * $state.Shown)
            $ui.Percent.Text = ('{0}%' -f [int][Math]::Floor($state.Shown * 100 + 0.0001))
        }

        for ($i = $state.Pending.Count - 1; $i -ge 0; $i--) {
            $p = $state.Pending[$i]
            if ($now -lt $p.At) { continue }
            $state.Pending.RemoveAt($i)
            $head = New-Object System.Windows.Shapes.Ellipse
            $head.Width = 4; $head.Height = 4; $head.Fill = $p.Brush
            $null = $ui.Sky.Children.Add($head)
            $null = $state.Rockets.Add(@{ El = $head; X = $p.X; Y = $p.Bottom; From = $p.Bottom; Top = $p.Top; T = 0.0; Brush = $p.Brush })
        }

        for ($i = $state.Rockets.Count - 1; $i -ge 0; $i--) {
            $k = $state.Rockets[$i]
            $k.T += $dt / 0.75
            if ($k.T -ge 1) {
                $ui.Sky.Children.Remove($k.El)
                $state.Rockets.RemoveAt($i)
                Burst $k
                continue
            }
            $ease = 1 - (1 - $k.T) * (1 - $k.T)
            $k.Y = $k.From + ($k.Top - $k.From) * $ease
            $k.X += [Math]::Sin($k.T * 9) * 0.25
            [System.Windows.Controls.Canvas]::SetLeft($k.El, $k.X - 2)
            [System.Windows.Controls.Canvas]::SetTop($k.El, $k.Y - 2)
            # A short trail of embers behind the rocket.
            if ($state.Random.Next(2) -eq 0) { New-Spark $k.X ($k.Y + 3) (($state.Random.NextDouble() - 0.5) * 12) 18 0.32 2.0 $k.Brush 0 0 }
        }

        for ($i = $state.Sparks.Count - 1; $i -ge 0; $i--) {
            $s = $state.Sparks[$i]
            $s.Life -= $dt
            if ($s.Life -le 0) {
                $ui.Sky.Children.Remove($s.El)
                $state.Sparks.RemoveAt($i)
                continue
            }
            $slow = [Math]::Max(0.0, 1 - $s.Drag * $dt)
            $s.VX *= $slow
            $s.VY = $s.VY * $slow + $s.G * $dt
            $s.X += $s.VX * $dt
            $s.Y += $s.VY * $dt
            $left = $s.Life / $s.Max
            $s.El.Opacity = [Math]::Min(1.0, $left * 1.4)
            $size = $s.Size
            if ($s.Grow -gt 0) {
                $size = $s.Size + $s.Grow * (1 - $left) * 0.3
                $s.El.Width = $size; $s.El.Height = $size
            }
            [System.Windows.Controls.Canvas]::SetLeft($s.El, $s.X - $size / 2)
            [System.Windows.Controls.Canvas]::SetTop($s.El, $s.Y - $size / 2)
        }
    } catch {}
}

)PS"
        R"PS(# The end of the install, in the window: the bar full (or the reason it is not), the buttons.
function Show-End([string]$title, [string]$status, [string]$detail, [bool]$celebrate) {
    $state.Finished = $true
    if (-not $ui) { return }
    try {
    if ($celebrate) {
        $state.Target = 1.0
        $state.Shown = 1.0
        $ui.Fill.Width = $ui.Track.ActualWidth
        $ui.Percent.Text = '100%'
    } else {
        $ui.Fill.Background = New-Object System.Windows.Media.SolidColorBrush ([System.Windows.Media.ColorConverter]::ConvertFromString('#C9474C'))
        $ui.Percent.Text = ''
    }
    $ui.Shine.Visibility = 'Collapsed'
    $ui.Title.Text = $title
    $ui.Status.Text = $status
    $ui.Detail.Text = $detail
    $ui.Subtitle.Text = ''
    $ui.MinButton.Visibility = 'Collapsed'
    $ui.OpenButton.Visibility = 'Visible'
    $ui.CloseButton.Visibility = 'Visible'
    # Enter opens, Esc closes; only now, so neither does anything while the update installs.
    $ui.OpenButton.IsDefault = $true
    $ui.CloseButton.IsCancel = $true
    Bring-Forward
    $null = $ui.OpenButton.Focus()
    if ($celebrate) { Start-Fireworks }
    } catch {}
}

# Waits for Open Dafin or Close. Dafin opened some other way (Start menu, a project file) counts
# as Open. Returns $true when Dafin is (to be) running.
function Wait-Choice {
    if (-not $ui) { return $false }
    $tick = 0
    while (-not $state.Action) {
        Pump 120
        $tick++
        if ($tick % 5 -eq 0) {
            # This install's own exe only, not a Dafin Nightly that has the same name.
            $mine = Get-Process -Name $procName -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
            if ($mine) { $state.Action = 'running' }
        }
    }
    $action = $state.Action
    try { [System.Windows.Media.CompositionTarget]::remove_Rendering($state.Renderer) } catch {}
    try { $ui.Window.Hide(); $ui.Window.Close() } catch {}
    if ($action -eq 'open') {
        # Started from here, not by the installer (which runs as administrator): Dafin runs at
        # the normal level, so drag and drop from File Explorer works.
        Start-Process -FilePath $exe
        return $true
    }
    return ($action -eq 'running')
}

# The new copy has to say it started (the marker it writes 8 s in). If it is gone without saying
# so, the kept version is copied back (UAC) and started.
function Watch-NewCopy {
    $seen = $false
    for ($i = 0; $i -lt {TIMEOUT}; $i++) {
        if (Test-Path -LiteralPath $marker) { return }
        if (Get-Process -Name $procName -ErrorAction SilentlyContinue) { $seen = $true }
        elseif ($seen) { break }
        Start-Sleep -Seconds 1
    }
    if (Test-Path -LiteralPath $marker) { return }
    # Still running but slow to say so: leave it. Only a copy that is gone is rolled back.
    if (Get-Process -Name $procName -ErrorAction SilentlyContinue) { return }
    if (Test-Path -LiteralPath $previous) {
        try {
            $copyArgs = '"' + $previous + '" "' + $installDir + '" /MIR /R:1 /W:1 /NFL /NDL /NJH /NJS /NP'
            Start-Process -FilePath robocopy.exe -ArgumentList $copyArgs -Verb RunAs -Wait -WindowStyle Hidden -ErrorAction Stop
            Set-Result 'rolledback'
            Start-Process -FilePath $exe
        } catch {}
    }
}

)PS"
        R"PS(try {
    Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase, System.Drawing -ErrorAction Stop
    [xml]$xaml = @'
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Width="500" Height="352" WindowStyle="None" AllowsTransparency="True" Background="Transparent"
        ResizeMode="NoResize" WindowStartupLocation="CenterScreen" ShowInTaskbar="True"
        FontFamily="Segoe UI Variable Text, Segoe UI" UseLayoutRounding="True" SnapsToDevicePixels="True"
        TextOptions.TextFormattingMode="Display">
  <Window.Resources>
    <Style x:Key="Pill" TargetType="Button">
      <Setter Property="Foreground" Value="#E8EDF5"/>
      <Setter Property="Background" Value="#252E44"/>
      <Setter Property="FontSize" Value="13.5"/>
      <Setter Property="FontWeight" Value="SemiBold"/>
      <Setter Property="Padding" Value="22,9"/>
      <Setter Property="Margin" Value="10,0,0,0"/>
      <Setter Property="Cursor" Value="Hand"/>
      <Setter Property="FocusVisualStyle" Value="{x:Null}"/>
      <Setter Property="Template">
        <Setter.Value>
          <ControlTemplate TargetType="Button">
            <Border x:Name="Bg" Background="{TemplateBinding Background}" CornerRadius="10"
                    Padding="{TemplateBinding Padding}">
              <ContentPresenter HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
            <ControlTemplate.Triggers>
              <Trigger Property="IsMouseOver" Value="True"><Setter TargetName="Bg" Property="Opacity" Value="0.86"/></Trigger>
              <Trigger Property="IsPressed" Value="True"><Setter TargetName="Bg" Property="Opacity" Value="0.7"/></Trigger>
            </ControlTemplate.Triggers>
          </ControlTemplate>
        </Setter.Value>
      </Setter>
    </Style>
  </Window.Resources>
  <Grid>
  <!-- The shadow has a layer of its own, so the fireworks never redraw it. -->
  <Border CornerRadius="18" Margin="16" Background="#0E131F">
    <Border.Effect>
      <DropShadowEffect BlurRadius="26" ShadowDepth="5" Opacity="0.55" Color="#000000"/>
    </Border.Effect>
  </Border>
  <Border x:Name="Card" CornerRadius="18" BorderThickness="1" BorderBrush="#2C3650" Margin="16">
    <Border.Background>
      <LinearGradientBrush StartPoint="0,0" EndPoint="0.4,1">
        <GradientStop Color="#1B2337" Offset="0"/>
        <GradientStop Color="#0E131F" Offset="1"/>
      </LinearGradientBrush>
    </Border.Background>
    <Grid>
      <Canvas x:Name="Sky" IsHitTestVisible="False" ClipToBounds="True"/>
      <Button x:Name="MinButton" Content="&#x2013;" HorizontalAlignment="Right" VerticalAlignment="Top"
              Margin="0,10,12,0" Width="30" Height="26" FontSize="14" Foreground="#7F8AA3" Cursor="Hand"
              FocusVisualStyle="{x:Null}">
        <Button.Template>
          <ControlTemplate TargetType="Button">
            <Border x:Name="Bg" Background="Transparent" CornerRadius="7">
              <ContentPresenter HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
            <ControlTemplate.Triggers>
              <Trigger Property="IsMouseOver" Value="True"><Setter TargetName="Bg" Property="Background" Value="#26304A"/></Trigger>
            </ControlTemplate.Triggers>
          </ControlTemplate>
        </Button.Template>
      </Button>
      <Grid Margin="30,26,30,24">
        <Grid.RowDefinitions>
          <RowDefinition Height="Auto"/>
          <RowDefinition Height="*"/>
          <RowDefinition Height="Auto"/>
          <RowDefinition Height="Auto"/>
          <RowDefinition Height="Auto"/>
          <RowDefinition Height="Auto"/>
        </Grid.RowDefinitions>
        <StackPanel Orientation="Horizontal" Grid.Row="0">
          <Border Width="52" Height="52" CornerRadius="14" Background="#1F2940" Margin="0,0,16,0">
            <Image x:Name="Logo" Width="38" Height="38" RenderOptions.BitmapScalingMode="HighQuality"/>
          </Border>
          <StackPanel VerticalAlignment="Center">
            <TextBlock x:Name="Title" FontSize="21" FontWeight="SemiBold" Foreground="#F4F7FB"/>
            <TextBlock x:Name="Subtitle" FontSize="12.5" Foreground="#8C97AD" Margin="0,3,0,0"/>
          </StackPanel>
        </StackPanel>
        <Grid Grid.Row="2" Margin="0,0,0,10">
          <TextBlock x:Name="Status" FontSize="13.5" Foreground="#D9E0EC" TextTrimming="CharacterEllipsis" Margin="0,0,56,0"/>
          <TextBlock x:Name="Percent" FontSize="13.5" FontWeight="SemiBold" Foreground="#F4F7FB" HorizontalAlignment="Right"/>
        </Grid>
        <Border x:Name="Track" Grid.Row="3" Height="10" CornerRadius="5" Background="#232C42">
          <Border x:Name="Fill" HorizontalAlignment="Left" Width="0" CornerRadius="5" ClipToBounds="True">
            <Border.Background>
              <LinearGradientBrush StartPoint="0,0" EndPoint="1,0">
                <GradientStop Color="#30C48D" Offset="0"/>
                <GradientStop Color="#3E9BFF" Offset="1"/>
              </LinearGradientBrush>
            </Border.Background>
            <Rectangle x:Name="Shine">
              <Rectangle.Fill>
                <LinearGradientBrush StartPoint="0,0" EndPoint="1,0">
                  <LinearGradientBrush.RelativeTransform>
                    <TranslateTransform X="-1"/>
                  </LinearGradientBrush.RelativeTransform>
                  <GradientStop Color="#00FFFFFF" Offset="0.25"/>
                  <GradientStop Color="#66FFFFFF" Offset="0.5"/>
                  <GradientStop Color="#00FFFFFF" Offset="0.75"/>
                </LinearGradientBrush>
              </Rectangle.Fill>
              <Rectangle.Triggers>
                <EventTrigger RoutedEvent="FrameworkElement.Loaded">
                  <BeginStoryboard>
                    <Storyboard RepeatBehavior="Forever">
                      <DoubleAnimation Storyboard.TargetProperty="(Rectangle.Fill).(Brush.RelativeTransform).(TranslateTransform.X)"
                                       From="-1" To="1" Duration="0:0:1.8"/>
                    </Storyboard>
                  </BeginStoryboard>
                </EventTrigger>
              </Rectangle.Triggers>
            </Rectangle>
          </Border>
        </Border>
        <TextBlock x:Name="Detail" Grid.Row="4" FontSize="12" Foreground="#77839B" TextWrapping="Wrap" Margin="0,10,0,0" MinHeight="32"/>
        <StackPanel Grid.Row="5" Orientation="Horizontal" HorizontalAlignment="Right" Margin="0,12,0,0">
          <Button x:Name="CloseButton" Style="{StaticResource Pill}" Visibility="Collapsed"/>
          <Button x:Name="OpenButton" Style="{StaticResource Pill}" Visibility="Collapsed" Foreground="#FFFFFF">
            <Button.Background>
              <LinearGradientBrush StartPoint="0,0" EndPoint="1,0">
                <GradientStop Color="#2BB884" Offset="0"/>
                <GradientStop Color="#3A8DF0" Offset="1"/>
              </LinearGradientBrush>
            </Button.Background>
          </Button>
        </StackPanel>
      </Grid>
    </Grid>
  </Border>
  </Grid>
</Window>
'@
    $window = [System.Windows.Markup.XamlReader]::Load((New-Object System.Xml.XmlNodeReader $xaml))
    $ui = @{ Window = $window }
    foreach ($name in 'Card', 'Sky', 'MinButton', 'Logo', 'Title', 'Subtitle', 'Status', 'Percent',
                      'Track', 'Fill', 'Shine', 'Detail', 'CloseButton', 'OpenButton') {
        $ui[$name] = $window.FindName($name)
    }
    $window.Title = $text.Title
    $ui.Title.Text = $text.Title
    $ui.Subtitle.Text = $text.Subtitle
    $ui.Status.Text = $text.Closing
    $ui.Percent.Text = '0%'
    $ui.OpenButton.Content = $text.Open
    $ui.CloseButton.Content = $text.Close
    $ui.MinButton.ToolTip = $text.Minimize
    # Dafin's own icon, saved by Dafin right before it closed; the exe's icon otherwise.
    try {
        $image = New-Object System.Windows.Media.Imaging.BitmapImage
        $image.BeginInit()
        $image.CacheOption = [System.Windows.Media.Imaging.BitmapCacheOption]::OnLoad
        if (Test-Path -LiteralPath $logo) {
            $image.UriSource = New-Object System.Uri $logo
        } else {
            $stream = New-Object System.IO.MemoryStream
            ([System.Drawing.Icon]::ExtractAssociatedIcon($exe)).ToBitmap().Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
            $stream.Position = 0
            $image.StreamSource = $stream
        }
        $image.EndInit()
        $ui.Logo.Source = $image
        $window.Icon = $image
    } catch {}
    $palette = '#F8B81C', '#E5484D', '#3E9BFF', '#30C48D', '#B26BFF', '#FF7AC6', '#FFE9A8'
    $state.Brushes = @(foreach ($hex in $palette) {
        $brush = New-Object System.Windows.Media.SolidColorBrush ([System.Windows.Media.ColorConverter]::ConvertFromString($hex))
        $brush.Freeze()
        $brush
    })
    $flash = New-Object System.Windows.Media.RadialGradientBrush
    $flashInner = [System.Windows.Media.ColorConverter]::ConvertFromString('#CCFFFFFF')
    $flashOuter = [System.Windows.Media.ColorConverter]::ConvertFromString('#00FFFFFF')
    $flash.GradientStops.Add((New-Object System.Windows.Media.GradientStop -ArgumentList $flashInner, 0.0))
    $flash.GradientStops.Add((New-Object System.Windows.Media.GradientStop -ArgumentList $flashOuter, 1.0))
    $flash.Freeze()
    $state.Flash = $flash

    $ui.Card.Add_MouseLeftButtonDown({ param($s, $e) try { [System.Windows.Window]::GetWindow($s).DragMove() } catch {} })
    $ui.MinButton.Add_Click({ param($s, $e) [System.Windows.Window]::GetWindow($s).WindowState = 'Minimized' })
    $ui.OpenButton.Add_Click({ $state.Action = 'open' })
    $ui.CloseButton.Add_Click({ $state.Action = 'close' })
    # Closing the window in the middle of the install would leave nobody to report how it went:
    # it goes to the taskbar instead. Once the install is over, closing is the same as Close.
    $window.Add_Closing({
        param($s, $e)
        if ($state.Finished) { if (-not $state.Action) { $state.Action = 'close' } }
        else { $e.Cancel = $true; $s.WindowState = 'Minimized' }
    })
    $state.Renderer = [System.EventHandler]{ param($s, $e) Step-Frame }
    [System.Windows.Media.CompositionTarget]::add_Rendering($state.Renderer)
    $window.Show()
    Bring-Forward
    try { [System.IO.File]::WriteAllText($windowMarker, [string]$PID) } catch {}
} catch {
    $ui = $null
}

# ---- 1. Dafin closes --------------------------------------------------------------------------
Set-Step 0.0 0.04 3 $text.Closing ''
while (Get-Process -Id $processId -ErrorAction SilentlyContinue) {
    Pump 200
    Set-Fraction 0
}

# ---- 2. Keep the version being replaced, so a copy that will not start can be put back --------
$total = 0
try { foreach ($f in [System.IO.Directory]::EnumerateFiles($installDir, '*', 'AllDirectories')) { $total++ } } catch {}
if ($total -lt 1) { $total = 1 }
Set-Step 0.04 0.30 ([Math]::Max(4, $total / 900)) $text.Backup $text.BackupDetail
Remove-Item -LiteralPath $copyLog -Force -ErrorAction SilentlyContinue
$copyWatch = @{ Path = $copyLog; Offset = 0; Carry = ''; Count = 0; Pattern = "`n" }
try {
    $copyArgs = '"' + $installDir + '" "' + $previous + '" /MIR /R:1 /W:1 /V /FP /NDL /NJH /NJS /NP /NC /NS /LOG:"' + $copyLog + '"'
    $copy = Start-Process -FilePath robocopy.exe -ArgumentList $copyArgs -WindowStyle Hidden -PassThru -ErrorAction Stop
    while (-not $copy.HasExited) {
        Pump 150
        Read-Log $copyWatch
        Set-Fraction ($copyWatch.Count / $total)
    }
} catch {}
Remove-Item -LiteralPath $copyLog -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $marker -Force -ErrorAction SilentlyContinue

)PS"
        R"PS(# ---- 3. The installer (the Windows permission prompt first) -----------------------------------
Set-Step 0.30 0.32 2 $text.Permission $text.PermissionDetail
Bring-Forward
Pump 60
Remove-Item -LiteralPath $setupLog -Force -ErrorAction SilentlyContinue
$setupArgs = @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', ('/LOG="' + $setupLog + '"'))
{SILENTRELAUNCH}
$code = 0
try {
    $setup = Start-Process -FilePath $installer -ArgumentList $setupArgs -Verb RunAs -PassThru -ErrorAction Stop
    $null = $setup.Handle
    Set-Step 0.32 0.97 ([Math]::Max(8, $total / 250)) $text.Installing $text.InstallingDetail
    $setupWatch = @{ Path = $setupLog; Offset = 0; Carry = ''; Count = 0; Pattern = 'Dest filename:' }
    while (-not $setup.HasExited) {
        Pump 150
        Read-Log $setupWatch
        Set-Fraction ($setupWatch.Count / $total)
    }
    $setup.WaitForExit()
    if ($setup.ExitCode -ne $null) { $code = $setup.ExitCode }
} catch {
    # 1223: the Windows permission prompt was declined.
    $native = 0
    if ($_.Exception.InnerException -is [System.ComponentModel.Win32Exception]) {
        $native = $_.Exception.InnerException.NativeErrorCode
    }
    if ($native -eq 1223 -or $_.Exception.Message -match 'cancel') {
        Set-Result 'cancelled'
        Show-End $text.CancelledTitle $text.Cancelled $text.CancelledDetail $false
    } else {
        Set-Result 'failed:start'
        Show-End $text.FailedTitle $text.Failed $text.FailedStartDetail $false
    }
    Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue
    $null = Wait-Choice
    exit 1
}
Remove-Item -LiteralPath $setupLog -Force -ErrorAction SilentlyContinue
if ($code -ne 0) {
    Set-Result ('failed:' + $code)
    Show-End $text.FailedTitle $text.Failed ($text.FailedDetail.Replace('{code}', [string]$code)) $false
    Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue
    $null = Wait-Choice
    exit 1
}
Set-Result 'ok'
# Installed: the copy started from here on is the new one, not a start to hold back.
Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue

# ---- 4. Done: fireworks and Open Dafin --------------------------------------------------------
if ($ui) {
    Remove-Item -LiteralPath $relaunchRequest -Force -ErrorAction SilentlyContinue
    Show-End $text.DoneTitle $text.Done $text.DoneDetail $true
    if (Wait-Choice) { Watch-NewCopy }
    exit 0
}
{NOWINDOWEND}
} finally {
    Remove-Item -LiteralPath $running -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $windowMarker -Force -ErrorAction SilentlyContinue
}
)PS";

// A PowerShell single-quoted string. PowerShell also ends such a string at a typographic
// apostrophe or quote (’ ‘ ‚ ‛), which translations use, so those are doubled too.
QString powerShellLiteral(const QString &text)
{
    QString out = QStringLiteral("'");
    for (const QChar c : text) {
        out += c;
        if (c == QLatin1Char('\'') || c == QChar(0x2018) || c == QChar(0x2019) || c == QChar(0x201A)
            || c == QChar(0x201B))
            out += c;
    }
    out += QLatin1Char('\'');
    return out;
}

} // namespace

QList<QPair<QString, QString>> installWindowTexts(const QString &version)
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("UpdateChecker", text); };
    const QList<QPair<const char *, QString>> texts = {
        {"Title", tr("Updating Dafin")},
        {"Subtitle", tr("Dafin %1 is on its way").arg(version)},
        {"Closing", tr("Closing Dafin…")},
        {"Backup", tr("Keeping your current version, just in case…")},
        {"BackupDetail", tr("If the new version won’t start, Dafin puts this one back by itself.")},
        {"Permission", tr("Waiting for your permission…")},
        {"PermissionDetail", tr("Windows asks whether Dafin may install the update. Choose Yes.")},
        {"Installing", tr("Installing Dafin %1…").arg(version)},
        {"InstallingDetail", tr("This takes a minute. You can keep using other apps meanwhile.")},
        {"DoneTitle", tr("Dafin %1 is ready").arg(version)},
        {"Done", tr("The update is installed.")},
        {"DoneDetail", tr("Everything you saved is right where you left it.")},
        {"CancelledTitle", tr("Update cancelled")},
        {"Cancelled", tr("The Windows permission prompt was declined or closed.")},
        {"CancelledDetail", tr("Dafin %1 stays downloaded. Open Dafin and choose Retry when you’re ready.").arg(version)},
        {"FailedTitle", tr("The update didn’t install")},
        {"Failed", tr("Your current version still works.")},
        // {code} is replaced by the installer's exit code.
        {"FailedDetail", tr("The installer stopped with code {code}. Open Dafin and choose Retry to try again.")},
        {"FailedStartDetail", tr("The installer couldn’t be started. Open Dafin and choose Retry to try again.")},
        {"Open", tr("Open Dafin")},
        {"Close", tr("Close")},
        {"Minimize", tr("Minimize")},
    };
    QList<QPair<QString, QString>> out;
    for (const auto &[key, value] : texts)
        out.append({QString::fromLatin1(key), value});
    return out;
}

QString windowsInstallTexts(const QString &version)
{
    QString out = QStringLiteral("@{\n");
    for (const auto &[key, value] : installWindowTexts(version))
        out += QStringLiteral("    %1 = %2\n").arg(key, powerShellLiteral(value));
    out += QLatin1Char('}');
    return out;
}

QString windowsInstallScript(const InstallScriptArgs &args)
{
    // Dafin: the helper shows a window while it works (a progress bar, then fireworks and Open
    // Dafin), so an update no longer looks like Dafin vanished. Without a window (no WPF) it
    // runs as before. /DRIFTUPDATE=1 is what makes a silent install launch the app again; with
    // the window, Open Dafin starts it instead, so the install never opens Dafin by itself.
    // Everything after the first lines runs inside try/finally, so the running marker goes
    // whatever happens, and each way out writes a result the next start reads.
    QString body = QString::fromUtf8(kWindowsHelper);
    if (args.relaunch) {
        body.replace(QStringLiteral("{SILENTRELAUNCH}"),
                     QStringLiteral("if (-not $ui) { $setupArgs += '/DRIFTUPDATE=1' }"));
        // No window: the installer started the new copy; watch it as before.
        body.replace(QStringLiteral("{NOWINDOWEND}"),
                     QStringLiteral("Remove-Item -LiteralPath $relaunchRequest -Force -ErrorAction SilentlyContinue\n"
                                    "Watch-NewCopy"));
    } else {
        body.replace(QStringLiteral("{SILENTRELAUNCH}"),
                     QStringLiteral("# Install on close: the installer leaves Dafin closed."));
        // No window, install on close: Dafin stays closed, unless it was opened while this ran.
        body.replace(QStringLiteral("{NOWINDOWEND}"),
                     QStringLiteral("if (Test-Path -LiteralPath $relaunchRequest) {\n"
                                    "    Remove-Item -LiteralPath $relaunchRequest -Force -ErrorAction SilentlyContinue\n"
                                    "    Start-Process $exe\n"
                                    "}"));
    }
    body = fill(body, args);
    // Last, so nothing in a translation is taken for a placeholder.
    body.replace(QStringLiteral("{TEXTS}"), windowsInstallTexts(args.version));
    body.replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
    return body;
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
