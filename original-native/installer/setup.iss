#ifndef StageDir
  #error Specify StageDir with build_installer.py.
#endif
#ifndef WebView2Setup
  #error Specify WebView2Setup with build_installer.py.
#endif
#define AppName "PvZ 2 SHUTTLE Original Native (Development)"
#define GameVersion "26.10.1"
#if TargetArch == "arm64"
  #define InnoArch "arm64"
#else
  #define InnoArch "x64os"
#endif
#define WebView2SetupName ExtractFileName(WebView2Setup)

[Setup]
AppId={{40EF8BB9-694E-4481-B9D3-2C0F983AEDE8}
AppName={#AppName}
AppVersion={#GameVersion}-dev
VersionInfoVersion={#GameVersion}
InfoBeforeFile={#StageDir}\README.txt
DefaultDirName={localappdata}\Programs\PvZ2SHUTTLE-OriginalNative
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\ShuttleNative.exe
OutputBaseFilename=PvZ2SHUTTLE-OriginalNative-Setup-{#GameVersion}-dev-{#TargetArch}
PrivilegesRequired=lowest
ArchitecturesAllowed={#InnoArch}
ArchitecturesInstallIn64BitMode={#InnoArch}
MinVersion=10.0
WizardStyle=modern
Compression=lzma2/fast
SolidCompression=no
CloseApplications=yes
AppMutex=Local\ShuttleOriginalNative26-40EF8BB9-694E-4481-B9D3-2C0F983AEDE8

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Excludes: "*.obb"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\game-data\sdcard\Android\obb\com.ea.game.pvz2_shu\main.460.com.ea.game.pvz2_shu.obb"; DestDir: "{app}\game-data\sdcard\Android\obb\com.ea.game.pvz2_shu"; Flags: ignoreversion nocompression
Source: "{#WebView2Setup}"; DestName: "{#WebView2SetupName}"; Flags: dontcopy nocompression

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\ShuttleNative.exe"; WorkingDir: "{app}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\ShuttleNative.exe"; WorkingDir: "{app}"; Description: "Launch the development build"; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
Type: files; Name: "{app}\shuttle-startup.log"
Type: filesandordirs; Name: "{app}\game-data\translated"
Type: filesandordirs; Name: "{app}\game-data\cache"
Type: filesandordirs; Name: "{app}\game-data\sdcard\Android\data\com.ea.game.pvz2_shu\cache"

[Code]
function HasWebView2Runtime(const Root: Integer): Boolean;
var
  Version: String;
  PackedVersion: Int64;
begin
  Result := False;
  if RegQueryStringValue(Root,
    'SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}',
    'pv', Version) and StrToVersion(Version, PackedVersion) then
    { ICoreWebView2_22 requires the WebView2 Runtime from Edge 122 or later. }
    Result := ComparePackedVersion(PackedVersion, PackVersionComponents(122, 0, 2365, 0)) >= 0;
end;

function EnsureWebView2Runtime: String;
var
  Status: Integer;
begin
  Result := '';
  if HasWebView2Runtime(HKLM32) or HasWebView2Runtime(HKCU32) then Exit;

  ExtractTemporaryFile('{#WebView2SetupName}');
  if not Exec(ExpandConstant('{tmp}\{#WebView2SetupName}'), '/silent /install', '',
    SW_HIDE, ewWaitUntilTerminated, Status) then
    Result := 'Could not start the bundled WebView2 Runtime installer. Windows error ' + IntToStr(Status) + '.'
  else if not (HasWebView2Runtime(HKLM32) or HasWebView2Runtime(HKCU32)) then
    Result := 'Could not install the required WebView2 Runtime. Installer code ' + IntToStr(Status) + '.';
end;

function IsWritableInstallDir: Boolean;
var
  Folder, Probe: String;
begin
  Folder := ExpandConstant('{app}');
  Result := ForceDirectories(Folder);
  if Result then begin
    Probe := AddBackslash(Folder) + 'shuttle-write-check-' + ExtractFileName(ExpandConstant('{tmp}'));
    Result := SaveStringToFile(Probe, '', False);
    if Result then DeleteFile(Probe);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  if IsWritableInstallDir then
    Result := EnsureWebView2Runtime
  else
    Result := 'Choose a folder your Windows account can write to. The development host stores its data there.';
end;
