#ifndef StageDir
  #error Specify StageDir with build_installer.py.
#endif
#ifndef WebView2Setup
  #error Specify WebView2Setup with build_installer.py.
#endif
#define PublicAppName "PvZ 2 SHUTTLE Original Native"
#define DevelopmentAppName PublicAppName + " (Development)"
#define GameVersion "26.11.1"
#if HostOnly == "1"
  #define AppName PublicAppName
  #define PackageVersion GameVersion
#else
  #define AppName DevelopmentAppName
  #define PackageVersion GameVersion + "-dev"
#endif
#if TargetArch == "arm64"
  #define InnoArch "arm64"
#else
  #define InnoArch "x64os"
#endif
#define WebView2SetupName ExtractFileName(WebView2Setup)
#define ObbFolder "game-data\sdcard\Android\obb\com.ea.game.pvz2_shu"

[Setup]
AppId={{40EF8BB9-694E-4481-B9D3-2C0F983AEDE8}
AppName={#AppName}
AppVersion={#PackageVersion}
VersionInfoVersion={#GameVersion}
InfoBeforeFile={#StageDir}\README.txt
DefaultDirName={localappdata}\Programs\PvZ2SHUTTLE-OriginalNative
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\ShuttleNative.exe
OutputBaseFilename={#OutputName}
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
#if HostOnly == "1"
Source: "{code:OriginalFile|0}"; DestDir: "{app}"; DestName: "shuttle.apk"; ExternalSize: {#ApkSize}; Hash: "{#ApkDigest}"; Check: CopyOriginalFile(0); Flags: external ignoreversion
Source: "{code:OriginalFile|1}"; DestDir: "{app}\{#ObbFolder}"; DestName: "{#ObbName}"; ExternalSize: {#ObbSize}; Hash: "{#ObbDigest}"; Check: CopyOriginalFile(1); Flags: external ignoreversion
#endif
Source: "{#StageDir}\*"; DestDir: "{app}"; Excludes: "*.obb"; Flags: ignoreversion recursesubdirs createallsubdirs
#if HostOnly == "0"
Source: "{#StageDir}\{#ObbFolder}\{#ObbName}"; DestDir: "{app}\{#ObbFolder}"; Flags: ignoreversion nocompression
#endif
Source: "{#WebView2Setup}"; DestName: "{#WebView2SetupName}"; Flags: dontcopy nocompression

[Icons]
Name: "{group}\SHUTTLE Settings"; Filename: "{app}\ShuttleNative.exe"; Parameters: "--settings"; WorkingDir: "{app}"
Name: "{group}\{#AppName}"; Filename: "{app}\ShuttleNative.exe"; WorkingDir: "{app}"
Name: "{group}\SHUTTLE Save Management"; Filename: "{app}\ShuttleNative.exe"; Parameters: "--manage-saves"; WorkingDir: "{app}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\ShuttleNative.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
Type: files; Name: "{app}\shuttle-startup.log"
Type: filesandordirs; Name: "{app}\game-data\translated"
Type: filesandordirs; Name: "{app}\game-data\cache"
Type: filesandordirs; Name: "{app}\game-data\sdcard\Android\data\com.ea.game.pvz2_shu\cache"

[Code]
#if HostOnly == "1"
var
  OriginalPage: TInputFileWizardPage;
  InputPath: array[0..1] of String;
  CopyInput: array[0..1] of Boolean;
  MigratedGroup: Boolean;

function InstalledFile(Index: Integer): String;
begin
  case Index of
    0: Result := ExpandConstant('{app}\shuttle.apk');
    1: Result := ExpandConstant('{app}\{#ObbFolder}\{#ObbName}');
  end;
end;

function OriginalFile(Param: String): String;
var
  Index: Integer;
begin
  Index := StrToInt(Param);
  Result := InputPath[Index];
  if Result = '' then Result := InstalledFile(Index);
end;

function CopyOriginalFile(Index: Integer): Boolean;
begin
  Result := CopyInput[Index];
end;

procedure InitializeWizard;
begin
  MigratedGroup := CompareText(WizardGroupValue, '{#DevelopmentAppName}') = 0;
  if MigratedGroup then WizardForm.GroupEdit.Text := '{#AppName}';

  OriginalPage := CreateInputFilePage(wpSelectDir, 'Original game files',
    'Select the files from SHUTTLE 26.11.1',
    'Setup checks and copies these files. When upgrading, leave the fields empty to reuse the existing files.');
  OriginalPage.Add('SHUTTLE 26.11.1 APK', 'Android APK (*.apk)|*.apk|All files (*.*)|*.*', '.apk');
  OriginalPage.Add('main.460 OBB', 'Android OBB (*.obb)|*.obb|All files (*.*)|*.*', '.obb');
  OriginalPage.Values[0] := ExpandConstant('{param:SHUTTLEAPK|}');
  OriginalPage.Values[1] := ExpandConstant('{param:SHUTTLEOBB|}');
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Folder: String;
begin
  if CurStep <> ssPostInstall then Exit;

  { Remove the obsolete shortcuts once the release shortcuts have been installed. }
  if MigratedGroup then
    Folder := ExpandConstant('{autoprograms}\{#DevelopmentAppName}')
  else
    Folder := ExpandConstant('{group}');
  DeleteFile(Folder + '\{#DevelopmentAppName}.lnk');
  DeleteFile(Folder + '\Uninstall {#DevelopmentAppName}.lnk');
  if MigratedGroup then begin
    DeleteFile(Folder + '\SHUTTLE Settings.lnk');
    DeleteFile(Folder + '\SHUTTLE Save Management.lnk');
    RemoveDir(Folder);
  end;
end;

function SelectedFile(Index: Integer): String;
begin
  Result := Trim(OriginalPage.Values[Index]);
  if Result = '' then Result := InstalledFile(Index)
  else Result := ExpandFileName(Result);
end;

function CheckOriginalFiles: String;
var
  Index: Integer;
  ExpectedSize, ActualSize: Int64;
  ExpectedDigest, Name: String;
begin
  Result := '';
  for Index := 0 to 1 do begin
    InputPath[Index] := SelectedFile(Index);
    CopyInput[Index] := CompareText(InputPath[Index], InstalledFile(Index)) <> 0;
    case Index of
      0: begin
        Name := 'SHUTTLE 26.11.1 APK';
        ExpectedSize := {#ApkSize};
        ExpectedDigest := '{#ApkDigest}';
      end;
      1: begin
        Name := 'main.460 OBB';
        ExpectedSize := {#ObbSize};
        ExpectedDigest := '{#ObbDigest}';
      end;
    end;
    if not FileSize64(InputPath[Index], ActualSize) then begin
      Result := 'Select the original ' + Name + '.';
      Exit;
    end;
    if (ActualSize <> ExpectedSize) or
       (CompareText(GetSHA256OfFile(InputPath[Index]), ExpectedDigest) <> 0) then begin
      Result := Name + ' does not match the required version.' + #13#10 + InputPath[Index];
      Exit;
    end;
  end;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Error: String;
begin
  Result := True;
  if CurPageID <> OriginalPage.ID then Exit;
  Error := CheckOriginalFiles;
  Result := Error = '';
  if not Result then begin
    Log(Error);
    if not WizardSilent then MsgBox(Error, mbError, MB_OK);
  end;
end;
#endif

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
    Result := 'Choose a folder your Windows account can write to. The game stores its data there.';
end;
