#define MyAppName "RYDM by waytoojayy"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "waytoojayy"
#define MyAppExeName "RYDM.vst3"

[Setup]
AppId={{D7B5A1C9-0D20-4E5F-8F21-6B1D1D0A7D31}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={localappdata}\Programs\Common\VST3
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=output
OutputBaseFilename=RYDM-Installer-Windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64
UninstallDisplayIcon={app}\RYDM.vst3\Contents\x86_64-win\RYDM.vst3

[Files]
Source: "..\build\out\RYDM.vst3\*"; DestDir: "{app}\RYDM.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion

[Dirs]
Name: "{app}\RYDM.vst3"; Flags: uninsalwaysuninstall

[Code]
function InitializeSetup(): Boolean;
begin
  Result := IsWin64;
  if not Result then
    MsgBox('RYDM requires 64-bit Windows 10 or Windows 11.', mbError, MB_OK);
end;
