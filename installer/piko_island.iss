#ifndef ExePath
  #define ExePath "..\build\piko-island.exe"
#endif

[Setup]
AppId={{9F2F8A1C-4B6D-4E53-9A2E-7D6C8A1B4201}
AppName=Piko Island
AppVersion=4.0.0
AppVerName=Piko Island 4.0.0
AppPublisher=Piko Island
DefaultDirName={autopf}\Piko Island
DefaultGroupName=Piko Island
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\build
OutputBaseFilename=PikoIsland-Setup-4.0.0-Windows
SetupIconFile=..\resources\piko.ico
UninstallDisplayIcon={app}\piko-island.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "turkish"; MessagesFile: "compiler:Languages\Turkish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "Launch Piko Island automatically at Windows sign-in"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#ExePath}"; DestDir: "{app}"; DestName: "piko-island.exe"; Flags: ignoreversion

[Icons]
Name: "{group}\Piko Island"; Filename: "{app}\piko-island.exe"
Name: "{group}\{cm:UninstallProgram,Piko Island}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Piko Island"; Filename: "{app}\piko-island.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "PikoIsland"; ValueData: """{app}\piko-island.exe"""; Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\piko-island.exe"; Description: "{cm:LaunchProgram,Piko Island}"; Flags: nowait postinstall skipifsilent
