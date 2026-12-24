; The Windows installer. windows.sh gives the Version and the Files.
[Setup]
AppId=io.github.delta9000.x3d-browser
AppName=X3D Browser
AppVersion={#Version}
AppPublisher=delta9000
AppPublisherURL=https://delta9000.github.io/x3d-cpp/reference/desktop-browser/
DefaultDirName={autopf}\X3D Browser
DisableProgramGroupPage=yes
; For this user, or for all of them after the question of Windows.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
ChangesAssociations=yes
SetupIconFile=x3d-browser.ico
UninstallDisplayIcon={app}\x3d-browser.exe
WizardStyle=modern

[Files]
Source: "{#Files}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\X3D Browser"; Filename: "{app}\x3d-browser.exe"

[Run]
Filename: "{app}\x3d-browser.exe"; Description: "Start X3D Browser"; Flags: nowait postinstall skipifsilent

; The types are those of x3d-browser.xml. Windows looks at a file's last extension only.
#define Classes "Software\Classes"
#define Program "x3d-browser.world"
[Registry]
Root: HKA; Subkey: "{#Classes}\{#Program}"; ValueType: string; ValueData: "3D world"; Flags: uninsdeletekey
Root: HKA; Subkey: "{#Classes}\{#Program}\DefaultIcon"; ValueType: string; ValueData: "{app}\x3d-browser.exe,0"
Root: HKA; Subkey: "{#Classes}\{#Program}\shell\open\command"; ValueType: string; ValueData: """{app}\x3d-browser.exe"" ""%1"""
#dim Extensions[8] {"x3d", "x3dz", "x3dv", "x3dvz", "x3dj", "wrl", "wrz", ""}
#define I
#sub Extension
Root: HKA; Subkey: "{#Classes}\.{#Extensions[I]}\OpenWithProgids"; ValueType: string; ValueName: "{#Program}"; Flags: uninsdeletevalue uninsdeletekeyifempty
; Another program keeps the types it has.
Root: HKA; Subkey: "{#Classes}\.{#Extensions[I]}"; ValueType: string; ValueData: "{#Program}"; Check: IsFree('.{#Extensions[I]}')
#endsub
#for {I = 0; Extensions[I] != ""; I++} Extension

[Code]
function IsFree(Extension: String): Boolean;
var
  Now: String;
begin
  Result := not RegQueryStringValue(HKCR, Extension, '', Now) or (Now = '') or (Now = '{#Program}');
end;

procedure Release(Extension: String);
var
  Now, Key: String;
begin
  Key := '{#Classes}\' + Extension;
  if RegQueryStringValue(HKA, Key, '', Now) and (Now = '{#Program}') then
    RegDeleteValue(HKA, Key, '');
  RegDeleteKeyIfEmpty(HKA, Key);
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usPostUninstall then
  begin
#sub Released
    Release('.{#Extensions[I]}');
#endsub
#for {I = 0; Extensions[I] != ""; I++} Released
  end;
end;
