#define AppName "PvZ Shuttle Reimagined"
#define AppExe "PvZ2SHUTTLE.exe"
#ifndef ReleaseVersion
  #error ReleaseVersion is required
#endif
#ifndef ReleaseStage
  #error ReleaseStage is required
#endif
#ifndef ReleaseLabel
  #define ReleaseLabel ReleaseVersion
#endif

[Setup]
AppId={{98500517-D322-4443-AB08-F60FDF85BC54}
AppName={#AppName}
AppVersion={#ReleaseVersion}
AppVerName={#AppName} {#ReleaseLabel}
AppPublisher=PvZ Shuttle Reimagined contributors
AppPublisherURL=https://github.com/MosesMuxiXie/pvz2-shuttle-reimagined
AppSupportURL=https://github.com/MosesMuxiXie/pvz2-shuttle-reimagined/issues
DefaultDirName={localappdata}\Programs\{#AppName}
DefaultGroupName={#AppName}
OutputBaseFilename=PvZ2SHUTTLE-Reimagined-Setup-{#ReleaseLabel}-win64
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#ReleaseStage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent
