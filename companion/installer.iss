; Makes dist\NubbDeck-Setup.exe from the built app (build NubbDeck.spec first).
; Open this file in Inno Setup and choose Build, Compile (Ctrl+F9).

; The version, from the third line of the app's __init__.py
#define VersionFile FileOpen(AddBackslash(SourcePath) + "streamdeck_companion\__init__.py")
#define Line1 FileRead(VersionFile)
#define Line2 FileRead(VersionFile)
#define Line3 FileRead(VersionFile)
#expr FileClose(VersionFile)
#define Version Copy(Line3, Pos('"', Line3) + 1, RPos('"', Line3) - Pos('"', Line3) - 1)
#define Exe "NubbDeck.exe"

[Setup]
; Never change AppId: it's how Windows knows an update from a new app
AppId={{7C1B5E0A-3D64-4F0B-9A57-52E8D1C6A2F4}
AppName=NubbDeck
AppVersion={#Version}
AppPublisher=SMAZY
; Only for the person installing it, so no administrator rights: %LOCALAPPDATA%\Programs\NubbDeck
PrivilegesRequired=lowest
DefaultDirName={autopf}\NubbDeck
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
; The app holds this while it runs: Setup and Uninstall ask for it to be quit (app.py, OneCopy)
AppMutex=NubbDeck_running,StreamdeckV2_running
CloseApplications=no
SetupIconFile=build\NubbDeck\NubbDeck.ico
UninstallDisplayIcon={app}\{#Exe}
OutputDir=dist
OutputBaseFilename=NubbDeck-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "Put a shortcut on the desktop"; Flags: unchecked

[InstallDelete]
; An update: no leftovers from the version before
Type: filesandordirs; Name: "{app}\_internal"
; Its name before Dec 2026
Type: files; Name: "{app}\StreamdeckV2.exe"
Type: files; Name: "{autoprograms}\Streamdeck.lnk"
Type: files; Name: "{autodesktop}\Streamdeck.lnk"

[Files]
Source: "dist\NubbDeck\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\NubbDeck"; Filename: "{app}\{#Exe}"; Parameters: "--show"; AppUserModelID: "NubbDeck"
Name: "{autodesktop}\NubbDeck"; Filename: "{app}\{#Exe}"; Parameters: "--show"; AppUserModelID: "NubbDeck"; Tasks: desktopicon

[Run]
Filename: "{app}\{#Exe}"; Parameters: "--show"; Description: "Open NubbDeck now"; Flags: nowait postinstall skipifsilent

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  CpuTask = 'NubbDeck CPU temperature';

{ The app's window is drawn by Microsoft's WebView2. Windows 11 has it; an old Windows 10 may not. }
function HasWebView2(): Boolean;
var
  Id, V: String;
begin
  Id := 'Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}';
  V := '';
  if not RegQueryStringValue(HKLM32, 'SOFTWARE\' + Id, 'pv', V) then
    RegQueryStringValue(HKCU, 'Software\' + Id, 'pv', V);
  Result := (V <> '') and (V <> '0.0.0.0');
end;

function InitializeSetup(): Boolean;
var
  Code: Integer;
begin
  Result := True;
  if not HasWebView2() then
    if SuppressibleMsgBox('NubbDeck needs Microsoft Edge WebView2, which this PC doesn''t have.' + #13#10#13#10 +
        'Open Microsoft''s download page now? Install the "Evergreen Bootstrapper" from there, then run this Setup again.',
        mbConfirmation, MB_YESNO, IDNO) = IDYES then
    begin
      ShellExec('open', 'https://developer.microsoft.com/microsoft-edge/webview2/', '', '', SW_SHOWNORMAL, ewNoWait, Code);
      Result := False;
    end;
end;

{ "Start with Windows" is a switch in the app. If it's already on, it now starts the installed copy. }
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and (RegValueExists(HKCU, RunKey, 'NubbDeck') or RegValueExists(HKCU, RunKey, 'StreamdeckV2')) then
  begin
    RegDeleteValue(HKCU, RunKey, 'StreamdeckV2');   { the name before Dec 2026 }
    RegWriteStringValue(HKCU, RunKey, 'NubbDeck', '"' + ExpandConstant('{app}\{#Exe}') + '"');
  end;
end;

{ Takes away what the app itself set up, if it points at this copy. The settings stay. }
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
  Code: Integer;
begin
  if CurUninstallStep <> usUninstall then
    Exit;
  if RegQueryStringValue(HKCU, RunKey, 'NubbDeck', Command) then
    if Pos(Lowercase(ExpandConstant('{app}\')), Lowercase(Command)) > 0 then
      RegDeleteValue(HKCU, RunKey, 'NubbDeck');
  if Exec(ExpandConstant('{cmd}'), '/c schtasks /query /tn "' + CpuTask + '" /xml | find /i "' + ExpandConstant('{app}') + '"',
          '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0) then
    ShellExec('runas', ExpandConstant('{sys}\schtasks.exe'), '/delete /tn "' + CpuTask + '" /f', '', SW_HIDE, ewWaitUntilTerminated, Code);
end;
