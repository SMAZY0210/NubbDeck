; Makes dist\StreamdeckV2-Setup.exe from the built app (build StreamdeckV2.spec first).
; Open this file in Inno Setup and choose Build, Compile (Ctrl+F9).

; The version, from the third line of the app's __init__.py
#define VersionFile FileOpen(AddBackslash(SourcePath) + "streamdeck_companion\__init__.py")
#define Line1 FileRead(VersionFile)
#define Line2 FileRead(VersionFile)
#define Line3 FileRead(VersionFile)
#expr FileClose(VersionFile)
#define Version Copy(Line3, Pos('"', Line3) + 1, RPos('"', Line3) - Pos('"', Line3) - 1)
#define Exe "StreamdeckV2.exe"

[Setup]
; Never change AppId: it's how Windows knows an update from a new app
AppId={{7C1B5E0A-3D64-4F0B-9A57-52E8D1C6A2F4}
AppName=Streamdeck
AppVersion={#Version}
AppPublisher=SMAZY
; Only for the person installing it, so no administrator rights: %LOCALAPPDATA%\Programs\StreamdeckV2
PrivilegesRequired=lowest
DefaultDirName={autopf}\StreamdeckV2
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
; The app holds this while it runs: Setup and Uninstall ask for it to be quit (app.py, OneCopy)
AppMutex=StreamdeckV2_running
CloseApplications=no
SetupIconFile=build\StreamdeckV2\StreamdeckV2.ico
UninstallDisplayIcon={app}\{#Exe}
OutputDir=dist
OutputBaseFilename=StreamdeckV2-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "Put a shortcut on the desktop"; Flags: unchecked

[InstallDelete]
; An update: no leftovers from the version before
Type: filesandordirs; Name: "{app}\_internal"

[Files]
Source: "dist\StreamdeckV2\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Streamdeck"; Filename: "{app}\{#Exe}"; AppUserModelID: "StreamdeckV2"
Name: "{autodesktop}\Streamdeck"; Filename: "{app}\{#Exe}"; AppUserModelID: "StreamdeckV2"; Tasks: desktopicon

[Run]
Filename: "{app}\{#Exe}"; Description: "Open Streamdeck now"; Flags: nowait postinstall skipifsilent

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  CpuTask = 'StreamdeckV2 CPU temperature';

{ "Start with Windows" is a switch in the app. If it's already on, it now starts the installed copy. }
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and RegValueExists(HKCU, RunKey, 'StreamdeckV2') then
    RegWriteStringValue(HKCU, RunKey, 'StreamdeckV2', '"' + ExpandConstant('{app}\{#Exe}') + '"');
end;

{ Takes away what the app itself set up, if it points at this copy. The settings stay. }
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
  Code: Integer;
begin
  if CurUninstallStep <> usUninstall then
    Exit;
  if RegQueryStringValue(HKCU, RunKey, 'StreamdeckV2', Command) then
    if Pos(Lowercase(ExpandConstant('{app}\')), Lowercase(Command)) > 0 then
      RegDeleteValue(HKCU, RunKey, 'StreamdeckV2');
  if Exec(ExpandConstant('{cmd}'), '/c schtasks /query /tn "' + CpuTask + '" /xml | find /i "' + ExpandConstant('{app}') + '"',
          '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0) then
    ShellExec('runas', ExpandConstant('{sys}\schtasks.exe'), '/delete /tn "' + CpuTask + '" /f', '', SW_HIDE, ewWaitUntilTerminated, Code);
end;
