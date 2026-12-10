; PvZ 2 SHUTTLE -- native Windows installer (Inno Setup 6).
;
; The input is always the CMake staging produced by tools/build_native_windows.ps1
; (dist/native-dev): PvZ2SHUTTLE.exe, content/, licenses/ and the MSVC runtime.
; Never point this at the legacy Python dist -- that is how a Python runtime ends up
; inside a "native" build.
;
; Build it with tools/build_installer.ps1, which locates ISCC, checks the staging and
; refuses to publish a setup that does not contain the game executable.
#ifndef Staging
  #define Staging "..\dist\native-dev"
#endif
#ifndef AppVersion
  #define AppVersion "26.10.1"
#endif
#define AppName "PvZ 2 SHUTTLE"
#define AppExe "PvZ2SHUTTLE.exe"
; The native client is a separate product from the Python build: the Python setup keeps
; {{8B3E4B3A-6C43-4B7E-9E55-2D6B4A1E7C21} and installs into {autopf}, this one installs per user into
; {localappdata}. Sharing the id would make one "upgrade" the other into a different directory and
; leave the first tree behind, so they get separate ids and are allowed to coexist.
#define AppId "{{C2A7F1D4-9B6E-4E2A-8F3C-5D1B7A9E4F60}"

[Setup]
AppId={#AppId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=PvZ 2 SHUTTLE Remake
DefaultDirName={localappdata}\Programs\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
; A plain user install: no elevation, no Program Files, no registry-wide state.
PrivilegesRequired=lowest
OutputDir=..\build\installer
OutputBaseFilename=PvZ2SHUTTLE-native-{#AppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
CloseApplications=yes
RestartApplications=no
UninstallDisplayIcon={app}\{#AppExe}
; No SetupIconFile: the repository ships no .ico, and naming a missing file only makes
; the compiler fail on an unrelated machine.

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional icons:"

[Files]
Source: "{#Staging}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

; Deliberately no [UninstallDelete]: progress lives in {userappdata}\PvZ2SHUTTLE\Native
; (defaultSavePath) and uninstalling must keep it. The legacy installer deleted
; {app}\save.json because it kept user data inside the install folder; the native build
; does not, so inheriting that rule would only delete something another copy owns.
