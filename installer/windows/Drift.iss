#ifndef MyAppVersion
  #define MyAppVersion "0.0.0"
#endif

#ifndef MyAppSource
  #define MyAppSource "dist\\bin"
#endif

;    /DNightly  builds the nightly channel installer: its own AppId, name and install
;               directory, so it sits beside a stable install instead of upgrading it.
;
;    /DArm64    builds the arm64 installer (default x64): only the allowed and 64-bit-mode
;               architecture and the output name change.
;
; Dafin uses its own AppIds so it never upgrades or removes an installed Drift.
; Never change either AppId: it is what lets an installer upgrade an existing install
; in place instead of leaving two copies behind. (The app was called Cadra before; these are
; the same AppIds, so installing Dafin replaces a Cadra install.)
#ifdef Arm64
  #define Arch "arm64"
  #define MyArchSpec "arm64"
#else
  #define Arch "x64"
  #define MyArchSpec "x64compatible"
#endif

#ifdef Nightly
  #define MyAppName "Dafin Nightly"
  #define MyAppId "FAEDEE19-55F3-4445-999A-19E5511A7F75"
  #define MyOutputBase "Dafin-Setup-Nightly-" + Arch
#else
  #define MyAppName "Dafin"
  #define MyAppId "873FEB4F-1F9C-446C-B88B-F39A64823BAA"
  #define MyOutputBase "Dafin-Setup-" + Arch
#endif
#define MyAppPublisher "Dafin (based on Drift by CutWire Studios)"
#define MyAppExeName "dafin.exe"

[Setup]
AppId={{{#MyAppId}}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppSupportURL=https://github.com/laur23212/Dafin/issues
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
; Not the previous install's Start menu folder: that one was named after Cadra.
UsePreviousGroup=no
ArchitecturesAllowed={#MyArchSpec}
ArchitecturesInstallIn64BitMode={#MyArchSpec}
Compression=lzma
SolidCompression=yes
; Dafin Premium look (resources/themes/bundled/dafin-premium). Needs Inno Setup 6.6 or newer.
; The artwork in art\ is drawn by tools/installer-art/generate.py, one file per display scale.
; A high-contrast Windows theme turns the dark style off by itself.
WizardStyle=modern dark windows11 hidebevels includetitlebar
DisableWelcomePage=no
WizardBackColor=#0A0E18
WizardBackImageFile=art\back-596.png,art\back-745.png,art\back-894.png,art\back-1192.png,art\back-1630.png
WizardImageFile=art\side-202.png,art\side-269.png,art\side-336.png,art\side-403.png,art\side-430.png,art\side-498.png,art\side-534.png
WizardImageBackColor=none
WizardSmallImageFile=art\small-58.png,art\small-77.png,art\small-97.png,art\small-116.png,art\small-124.png,art\small-143.png,art\small-159.png
WizardSmallImageBackColor=none
; Path is relative to this script. Without these two, setup runs under the stock
; Inno icon and the Apps & Features entry falls back to a generic one.
SetupIconFile=..\..\resources\windows\drift.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
#ifndef Nightly
ChangesAssociations=yes
#endif
OutputDir=output
OutputBaseFilename={#MyOutputBase}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
; The stock text without its advice to close all other applications.
WelcomeLabel2=This will install [name/ver] on your computer.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; The install progress bar, unpacked by [Code]. First in the list: with SolidCompression a file
; further down takes long to reach.
Source: "art\progress-track.png"; Flags: dontcopy
Source: "art\progress-fill.png"; Flags: dontcopy
; The fireworks of the finished page.
Source: "art\fireworks-*.png"; Flags: dontcopy
; Recursive: alongside the exe and its Qt runtime this carries the bundled
; effects\, transitions\, effect-templates\ and audio-effects\ package
; directories, which the app resolves relative to the executable.
Source: "{#MyAppSource}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; The document icon of Dafin project files (.drift): navy page with the green laurel leaf. Kept apart from
; the app icon, the way Filmora shows its .wfp files, so the exe, shortcuts and taskbar keep dafin.exe's icon.
Source: "..\..\resources\windows\dafin-file.ico"; DestDir: "{app}"; Flags: ignoreversion

; Shortcuts left by an install from when the app was called Cadra, and the executable from
; before it was renamed dafin.exe ([Files] copies over the folder, it never removes anything).
[InstallDelete]
Type: files; Name: "{app}\drift.exe"
#ifdef Nightly
Type: filesandordirs; Name: "{autoprograms}\Cadra Nightly"
Type: files; Name: "{autodesktop}\Cadra Nightly.lnk"
#else
Type: filesandordirs; Name: "{autoprograms}\Cadra"
Type: files; Name: "{autodesktop}\Cadra.lnk"
#endif

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

#ifndef Nightly
; Deliberately stable-only. A nightly registering the same ProgID would have its uninstaller
; delete the association out from under the stable install (uninsdeletekey), and two channels
; fighting over which opens a .drift file helps nobody.
[Registry]
; The file type registered under the app's earlier name.
Root: HKCR; Subkey: "Cadra.Project"; Flags: deletekey
Root: HKCR; Subkey: ".drift"; ValueType: string; ValueName: ""; ValueData: "Dafin.Project"; Flags: uninsdeletevalue
Root: HKCR; Subkey: "Dafin.Project"; ValueType: string; ValueName: ""; ValueData: "Dafin Project"; Flags: uninsdeletekey
Root: HKCR; Subkey: "Dafin.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\dafin-file.ico"
Root: HKCR; Subkey: "Dafin.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""
#endif

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent
; Silent in-app updates pass /DRIFTUPDATE=1. skipifsilent would otherwise leave Drift closed.
; Dafin: started through explorer.exe, not directly. The in-app update runs this installer as
; administrator (-Verb RunAs), so a direct start made Dafin run as administrator too, and Windows
; then blocks drag and drop from File Explorer into it (UIPI). explorer.exe hands the start to the
; user's own shell, so Dafin runs at the normal level, like a start from the Start menu.
Filename: "{win}\explorer.exe"; Parameters: """{app}\{#MyAppExeName}"""; Flags: nowait; Check: LaunchAfterSilentUpdate

[Code]
// The green-to-blue progress bar of the Premium look, drawn over the standard one.
var
  BarTrack, BarFill: TBitmapImage;

function NewBarImage(const FileName: String): TBitmapImage;
var
  Gauge: TNewProgressBar;
begin
  ExtractTemporaryFile(FileName);
  Gauge := WizardForm.ProgressGauge;
  Result := TBitmapImage.Create(WizardForm);
  Result.Parent := Gauge.Parent;
  Result.SetBounds(Gauge.Left, Gauge.Top + (Gauge.Height - ScaleY(10)) div 2, Gauge.Width, ScaleY(10));
  Result.BackColor := clNone;
  Result.Stretch := True;
  Result.PngImage.LoadFromFile(ExpandConstant('{tmp}\') + FileName);
end;

procedure InitializeWizard;
begin
  BarTrack := NewBarImage('progress-track.png');
  BarFill := NewBarImage('progress-fill.png');
  BarFill.Visible := False;
  WizardForm.ProgressGauge.Visible := False;
end;

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var
  Done, Total: Extended;
  Filled: Integer;
begin
  if MaxProgress <= 0 then
    Exit;
  // Through Extended: the byte counts times a width would overflow an Integer.
  Done := CurProgress;
  Total := MaxProgress;
  Filled := Round(Done / Total * BarTrack.Width);
  if Filled < BarFill.Height then
    Exit;
  BarFill.Width := Filled;
  BarFill.Visible := True;
end;

// Fireworks on the finished page, after those at the end of an in-app update (UpdateSafety.cpp):
// 8 rockets with trails and bursts in seven colours, about 4 seconds. They are drawn in advance
// (art\fireworks-NN.png, the Dafin card with the show on it) and played on the page's left image:
// moving a picture per spark kept the page from painting. A silent install has no finished page.
const
  FireFrames = 44;
  FireStep = 100;

var
  Show: TBitmapImage;
  FireTimer: Longword;
  FireStart: DWORD;
  FireShown: Integer;

function SetTimer(hWnd, nIDEvent, uElapse, lpTimerFunc: Longword): Longword;
  external 'SetTimer@user32.dll stdcall';
function KillTimer(hWnd, nIDEvent: Longword): BOOL;
  external 'KillTimer@user32.dll stdcall';
function GetTickCount: DWORD;
  external 'GetTickCount@kernel32.dll stdcall';

function FrameName(Number: Integer): String;
begin
  Result := Format('fireworks-%.2d.png', [Number]);
end;

procedure StopFireworks;
begin
  if FireTimer = 0 then
    Exit;
  KillTimer(0, FireTimer);
  FireTimer := 0;
  // Off again: the card underneath is as it was.
  Show.Visible := False;
end;

procedure FireworksTick(Arg1, Arg2, Arg3, Arg4: Longword);
var
  Number: Integer;
begin
  // By the clock, so a slow computer skips frames instead of stretching the show.
  Number := (GetTickCount - FireStart) div FireStep;
  if Number >= FireFrames then
    StopFireworks
  else if Number <> FireShown then
  begin
    FireShown := Number;
    Show.PngImage.LoadFromFile(ExpandConstant('{tmp}\') + FrameName(Number));
    Show.Visible := True;
  end;
end;

procedure StartFireworks;
var
  I: Integer;
  Card: TBitmapImage;
begin
  for I := 0 to FireFrames - 1 do
    ExtractTemporaryFile(FrameName(I));
  // A layer of its own over the card: Inno's own picture is left alone.
  Card := WizardForm.WizardBitmapImage2;
  Show := TBitmapImage.Create(WizardForm);
  Show.Parent := Card.Parent;
  Show.SetBounds(Card.Left, Card.Top, Card.Width, Card.Height);
  Show.BackColor := clNone;
  Show.Stretch := True;
  Show.Visible := False;
  FireShown := -1;
  FireStart := GetTickCount;
  FireTimer := SetTimer(0, 0, 40, CreateCallback(@FireworksTick));
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and not WizardSilent then
    StartFireworks;
end;

procedure DeinitializeSetup;
begin
  // The timer must not outlive the script it calls.
  StopFireworks;
end;

function LaunchAfterSilentUpdate: Boolean;
begin
  Result := ExpandConstant('{param:DRIFTUPDATE|}') = '1';
end;
