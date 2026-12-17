#ifndef StageDir
  #error Specify StageDir with build_installer.py.
#endif
#ifndef WebView2Setup
  #error Specify WebView2Setup with build_installer.py.
#endif
#define PublicAppName "PvZ 2 SHUTTLE Original Native"
#define DevelopmentAppName PublicAppName + " (Development)"
#define GameVersion "26.11.1"
#if HostOnly == "1" || Offline == "1"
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
#define IconFile "shuttle.ico"

[Setup]
#ifdef IsolatedTest
AppId={{146CB8B7-DDB1-4D43-9231-35E9226BE899}
Uninstallable=no
CreateUninstallRegKey=no
UsePreviousAppDir=no
UsePreviousGroup=no
DefaultDirName={tmp}\ShuttleInstallTest
#else
AppId={{40EF8BB9-694E-4481-B9D3-2C0F983AEDE8}
DefaultDirName={localappdata}\Programs\PvZ2SHUTTLE-OriginalNative
#endif
AppName={#AppName}
AppVersion={#PackageVersion}
VersionInfoVersion={#GameVersion}
InfoBeforeFile={#StageDir}\README.txt
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={code:InstalledIcon}
OutputBaseFilename={#OutputName}
PrivilegesRequired=lowest
ArchitecturesAllowed={#InnoArch}
ArchitecturesInstallIn64BitMode={#InnoArch}
MinVersion=10.0
WizardStyle=modern
#if WebView2Bootstrap == "1"
Compression=lzma2/normal
LZMANumBlockThreads=8
LZMABlockSize=65536
LZMAUseSeparateProcess=yes
#else
Compression=lzma2/fast
#endif
SolidCompression=no
#if DiskParts == "1"
DiskSpanning=yes
DiskSliceSize=1900000000
SlicesPerDisk=1
#endif
CloseApplications=yes
SetupMutex=Local\ShuttleOriginalNativeSetup-40EF8BB9-694E-4481-B9D3-2C0F983AEDE8
AppMutex=Local\ShuttleOriginalNative26-40EF8BB9-694E-4481-B9D3-2C0F983AEDE8

[Files]
#if HostOnly == "1"
Source: "{#StageDir}\..\upgrade-obb.exe"; Flags: dontcopy
Source: "{#StageDir}\..\obb-460.9.delta"; Flags: dontcopy
Source: "{code:OriginalFile|0}"; DestDir: "{app}"; DestName: "shuttle.apk"; ExternalSize: {#ApkSize}; Hash: "{#ApkDigest}"; Check: CopyOriginalFile(0); Flags: external ignoreversion; BeforeInstall: PreserveDestination
Source: "{code:OriginalFile|1}"; DestDir: "{app}\{#ObbFolder}"; DestName: "{#ObbName}"; ExternalSize: {#ObbSize}; Hash: "{#ObbDigest}"; Check: CopyOriginalFile(1); Flags: external ignoreversion; BeforeInstall: PreserveDestination
#endif
Source: "{#StageDir}\*"; DestDir: "{app}"; Excludes: "*.obb,shuttle.apk,shuttle-window.exe"; Flags: ignoreversion recursesubdirs createallsubdirs; BeforeInstall: PreserveDestination
#if HostOnly == "0"
Source: "{#StageDir}\shuttle.apk"; DestDir: "{app}"; Flags: ignoreversion; Check: NeedBundledInput(0); BeforeInstall: PreserveDestination
  #if WebView2Bootstrap == "1"
Source: "{#StageDir}\{#ObbFolder}\{#ObbName}"; DestDir: "{app}\{#ObbFolder}"; Flags: ignoreversion; Check: NeedBundledInput(1); BeforeInstall: PreserveDestination
  #else
Source: "{#StageDir}\{#ObbFolder}\{#ObbName}"; DestDir: "{app}\{#ObbFolder}"; Flags: ignoreversion nocompression; Check: NeedBundledInput(1); BeforeInstall: PreserveDestination
  #endif
#endif
Source: "{#StageDir}\shuttle-window.exe"; DestDir: "{app}"; Flags: ignoreversion; BeforeInstall: PreserveDestination; AfterInstall: GenerateAppIcon
Source: "{#WebView2Setup}"; DestName: "{#WebView2SetupName}"; Flags: dontcopy nocompression

[Icons]
#ifndef IsolatedTest
Name: "{group}\SHUTTLE Settings"; Filename: "{app}\ShuttleNative.exe"; Parameters: "--settings"; WorkingDir: "{app}"; IconFilename: "{code:InstalledIcon}"
Name: "{group}\{#AppName}"; Filename: "{app}\ShuttleNative.exe"; WorkingDir: "{app}"; IconFilename: "{code:InstalledIcon}"
Name: "{group}\SHUTTLE Save Management"; Filename: "{app}\ShuttleNative.exe"; Parameters: "--manage-saves"; WorkingDir: "{app}"; IconFilename: "{code:InstalledIcon}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"; IconFilename: "{code:InstalledIcon}"
#endif

[Run]
Filename: "{app}\ShuttleNative.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
Type: files; Name: "{app}\shuttle-startup.log"
Type: files; Name: "{app}\shuttle-startup.previous.log"
Type: files; Name: "{app}\shuttle-startup.fallback.log"
Type: files; Name: "{app}\{#IconFile}"
Type: filesandordirs; Name: "{app}\game-data\translated"
Type: filesandordirs; Name: "{app}\game-data\aot"
Type: filesandordirs; Name: "{app}\game-data\cache"
Type: filesandordirs; Name: "{app}\game-data\sdcard\Android\data\com.ea.game.pvz2_shu\cache"

[Code]
const
  ImageIcon = 1;
  LoadFromFile = $0010;
  SetIcon = $0080;
  SmallIcon = 0;
  LargeIcon = 1;
  SmallWidth = 49;
  SmallHeight = 50;
  LargeWidth = 11;
  LargeHeight = 12;
  RollbackSuffix = '.shuttle-previous';
  JournalHeader = 'SHUTTLE upgrade v1';

var
  Originals, Backups: TArrayOfString;
  InstallCommitted: Boolean;
  PendingPath, CommittedPath: String;
  RecoveryPending, RecoveryCommitted, RecoveryFailed: Boolean;

function ReplaceOriginal(Backup, Destination: String; Flags: Cardinal): Boolean;
  external 'MoveFileExW@kernel32.dll stdcall';

procedure RecoverFile(RelativeName: String);
var
  Destination, Backup: String;
begin
  Destination := AddBackslash(ExpandConstant('{app}')) + RelativeName;
  Backup := Destination + RollbackSuffix;
  if not FileExists(Backup) then Exit;
  if RecoveryPending then begin
    if ReplaceOriginal(Backup, Destination, 9) then begin
      Log('update-recovery restored=' + RelativeName);
      Exit;
    end;
  end else if RecoveryCommitted then begin
    if DeleteFile(Backup) then begin
      Log('update-recovery cleaned=' + RelativeName);
      Exit;
    end;
  end;
  Log('UPDATE-002 recovery=blocked file=' + RelativeName);
  RecoveryFailed := True;
end;

function RecoverInterruptedSetup: String;
var
  Marker: String;
  Header: AnsiString;
begin
  Result := 'UPDATE-002  Could not recover the previous installation. Close the game and retry setup.';
  PendingPath := ExpandConstant('{app}\.shuttle-upgrade.pending');
  CommittedPath := ExpandConstant('{app}\.shuttle-upgrade.complete');
  RecoveryPending := FileExists(PendingPath);
  RecoveryCommitted := FileExists(CommittedPath);
  if RecoveryPending and RecoveryCommitted then Exit;
  if RecoveryPending then Marker := PendingPath else Marker := CommittedPath;
  if RecoveryPending or RecoveryCommitted then begin
    if not LoadStringFromFile(Marker, Header) then Exit;
    if String(Header) <> JournalHeader then Exit;
  end;
  RecoveryFailed := False;
  #include StageDir + "\..\recover-files.iss"
  if RecoveryFailed then Exit;
  if (RecoveryPending or RecoveryCommitted) and not DeleteFile(Marker) then Exit;
  Result := '';
end;

{ Inno removes new files on cancellation but does not restore overwritten ones.
  Keep the old file on the same volume until ssPostInstall. Only package
  destinations are journalled. Never enumerate player files or directories. }
procedure PreserveFile(Destination: String);
var
  Backup: String;
  Index: Integer;
begin
  if not FileExists(Destination) then Exit;
  Index := GetArrayLength(Originals);
  Backup := Destination + RollbackSuffix;
  if FileExists(Backup) or DirExists(Backup) then
    RaiseException('UPDATE-001  A previous installation backup already exists.');
  if Index = 0 then begin
    if FileExists(PendingPath) or not SaveStringToFile(PendingPath, JournalHeader, False) then
      RaiseException('UPDATE-001  Could not record the start of the upgrade.');
  end;
  SetArrayLength(Originals, Index + 1);
  SetArrayLength(Backups, Index + 1);
  Originals[Index] := Destination;
  if not ReplaceOriginal(Destination, Backup, 8) then
    RaiseException('UPDATE-001  Close the game and any programs using ' +
      ExtractFileName(Destination) + ', then retry the installation.');
  Backups[Index] := Backup;
  Log('update-backup index=' + IntToStr(Index) + ' file=' + ExtractFileName(Destination));
end;

procedure PreserveDestination;
begin
  PreserveFile(ExpandConstant(CurrentFileName));
end;

procedure DeinitializeSetup;
var
  Index, Restored, Failed: Integer;
begin
  if GetArrayLength(Originals) = 0 then Exit;
  Restored := 0;
  Failed := 0;
  for Index := GetArrayLength(Originals) - 1 downto 0 do begin
    if Backups[Index] = '' then Continue;
    if InstallCommitted then begin
      if not DeleteFile(Backups[Index]) then begin
        Failed := Failed + 1;
        Log('update-backup cleanup=pending path=' + Backups[Index]);
      end;
    end else if ReplaceOriginal(Backups[Index], Originals[Index], 9) then
      Restored := Restored + 1
    else begin
      Failed := Failed + 1;
      Log('UPDATE-002 rollback=failed backup=' + Backups[Index] +
        ' win32=' + IntToStr(DLLGetLastError));
    end;
  end;
  if InstallCommitted then
    Log('update-result=committed files=' + IntToStr(GetArrayLength(Originals)))
  else
    Log('update-result=aborted restored=' + IntToStr(Restored) + ' failed=' + IntToStr(Failed));
  if Failed = 0 then begin
    if InstallCommitted then DeleteFile(CommittedPath) else DeleteFile(PendingPath);
  end else if not InstallCommitted then
    SuppressibleMsgBox('UPDATE-002  Setup could not restore all files. Keep the .shuttle-previous files and retry installation.',
      mbError, MB_OK, IDOK);
end;

#if HostOnly == "1"
var
  OriginalPage: TInputFileWizardPage;
  InputPath: array[0..1] of String;
  CopyInput: array[0..1] of Boolean;
#else
var
  ReuseInput: array[0..1] of Boolean;
#endif
#if HostOnly == "1" || Offline == "1"
var
  MigratedGroup: Boolean;
#endif

function InstalledIcon(Param: String): String;
begin
  Result := ExpandConstant('{app}\{#IconFile}');
  if not FileExists(Result) then Result := ExpandConstant('{app}\ShuttleNative.exe');
end;

function LoadImage(Instance: THandle; Filename: String; ImageType: Cardinal;
  Width, Height: Integer; Flags: Cardinal): THandle;
  external 'LoadImageW@user32.dll stdcall';

function GetSystemMetrics(Index: Integer): Integer;
  external 'GetSystemMetrics@user32.dll stdcall';

procedure SetWizardIcon(const Filename: String; IconKind, WidthMetric, HeightMetric: Integer);
var
  Icon: THandle;
begin
  Icon := LoadImage(0, Filename, ImageIcon, GetSystemMetrics(WidthMetric),
    GetSystemMetrics(HeightMetric), LoadFromFile);
  { The icon handles live for the lifetime of the Setup process. }
  if Icon <> 0 then SendMessage(WizardForm.Handle, SetIcon, IconKind, LongInt(Icon));
end;

procedure GenerateAppIcon;
var
  Status: Integer;
  Filename: String;
begin
  PreserveFile(ExpandConstant('{app}\{#IconFile}'));
  if not Exec(ExpandConstant('{app}\shuttle-window.exe'), '--write-app-icon',
    ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, Status) then
    Log('Could not start the icon generator. Windows error ' + IntToStr(Status) + '.')
  else if Status <> 0 then
    Log('The game icon could not be generated. Exit code ' + IntToStr(Status) + '.')
  else
    Log('Generated the game icon from shuttle.apk.');

  Filename := ExpandConstant('{app}\{#IconFile}');
  if WizardSilent or not FileExists(Filename) then Exit;
  SetWizardIcon(Filename, LargeIcon, LargeWidth, LargeHeight);
  SetWizardIcon(Filename, SmallIcon, SmallWidth, SmallHeight);
  InitializeBitmapImageFromIcon(WizardForm.WizardSmallBitmapImage, Filename, clNone, [48, 64, 96, 128, 192]);
end;

function InstalledFile(Index: Integer): String;
begin
  case Index of
    0: Result := ExpandConstant('{app}\shuttle.apk');
    1: Result := ExpandConstant('{app}\{#ObbFolder}\{#ObbName}');
  end;
end;

#if HostOnly == "1"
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

#else
function NeedBundledInput(Index: Integer): Boolean;
begin
  Result := not ReuseInput[Index];
end;

function MatchesInput(Index: Integer; Expected: String): Boolean;
var
  Name: String;
begin
  Result := False;
  Name := InstalledFile(Index);
  if not FileExists(Name) then Exit;
  try
    Result := CompareText(GetSHA256OfFile(Name), Expected) = 0;
  except
    Log('update-input verification=unavailable file=' + ExtractFileName(Name));
  end;
  if Result then Log('update-input reuse=verified file=' + ExtractFileName(Name));
end;
#endif

#if HostOnly == "1" || Offline == "1"
procedure InitializeWizard;
begin
  MigratedGroup := CompareText(WizardGroupValue, '{#DevelopmentAppName}') = 0;
  if MigratedGroup then WizardForm.GroupEdit.Text := '{#AppName}';

#if HostOnly == "1"
  OriginalPage := CreateInputFilePage(wpSelectDir, 'Original game files',
    'Select the files from SHUTTLE 26.11.1',
    'Setup checks and copies these files. When upgrading, leave the fields empty to reuse the existing files.');
  OriginalPage.Add('SHUTTLE 26.11.1 APK', 'Android APK (*.apk)|*.apk|All files (*.*)|*.*', '.apk');
  OriginalPage.Add('main.460 OBB (460.1, 460.2 or 460.9)', 'Android OBB (*.obb)|*.obb|All files (*.*)|*.*', '.obb');
  OriginalPage.Values[0] := ExpandConstant('{param:SHUTTLEAPK|}');
  OriginalPage.Values[1] := ExpandConstant('{param:SHUTTLEOBB|}');
#endif
end;

#endif

procedure CurStepChanged(CurStep: TSetupStep);
#if !defined(IsolatedTest) && (HostOnly == "1" || Offline == "1")
var
  Folder: String;
#endif
begin
  if CurStep <> ssPostInstall then Exit;
  if (GetArrayLength(Originals) > 0) and not ReplaceOriginal(PendingPath, CommittedPath, 8) then
    RaiseException('UPDATE-002  Could not commit the upgrade. Retry setup.');
  InstallCommitted := True;

#if !defined(IsolatedTest) && (HostOnly == "1" || Offline == "1")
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
#endif
end;

#if HostOnly == "1"
function SelectedFile(Index: Integer): String;
begin
  Result := Trim(OriginalPage.Values[Index]);
  if Result = '' then Result := InstalledFile(Index)
  else Result := ExpandFileName(Result);
end;

function UpgradeOriginalOBB: Boolean;
var
  Output, Delta, Tool: String;
  Status: Integer;
begin
  Result := False;
  Tool := ExpandConstant('{tmp}\upgrade-obb.exe');
  Delta := ExpandConstant('{tmp}\obb-460.9.delta');
  Output := ExpandConstant('{tmp}\updated.obb');
  if not FileExists(Tool) then ExtractTemporaryFile('upgrade-obb.exe');
  if not FileExists(Delta) then ExtractTemporaryFile('obb-460.9.delta');
  if FileExists(Output) and not DeleteFile(Output) then Exit;
  if not Exec(Tool, '"' + InputPath[1] + '" "' + Delta + '" "' + Output + '"',
              '', SW_HIDE, ewWaitUntilTerminated, Status) then Exit;
  if (Status <> 0) or not FileExists(Output) then Exit;
  if CompareText(GetSHA256OfFile(Output), '{#ObbDigest}') <> 0 then Exit;
  InputPath[1] := Output;
  CopyInput[1] := True;
  Result := True;
end;

function CheckOriginalFiles: String;
var
  Index: Integer;
  Digest, ExpectedDigest, Name: String;
begin
  Result := '';
  for Index := 0 to 1 do begin
    InputPath[Index] := SelectedFile(Index);
    CopyInput[Index] := CompareText(InputPath[Index], InstalledFile(Index)) <> 0;
    case Index of
      0: begin
        Name := 'SHUTTLE 26.11.1 APK';
        ExpectedDigest := '{#ApkDigest}';
      end;
      1: begin
        Name := 'main.460 OBB';
        ExpectedDigest := '{#ObbDigest}';
      end;
    end;
    if not FileExists(InputPath[Index]) then begin
      Result := 'Select the original ' + Name + '.';
      Exit;
    end;
    Digest := GetSHA256OfFile(InputPath[Index]);
    if (Index = 1) and ((CompareText(Digest, '{#Obb4601}') = 0) or
                        (CompareText(Digest, '{#Obb4602}') = 0)) then begin
      Log('Updating the verified OBB copy to 460.9');
      if not UpgradeOriginalOBB then
        Result := 'Cannot update the OBB copy. Check free space or use the all-in-one installer.';
      Exit;
    end;
    if CompareText(Digest, ExpectedDigest) <> 0 then begin
      Result := Name + ' failed SHA-256 verification. Select the extracted file or use the all-in-one installer.';
      Exit;
    end;
  end;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Error: String;
begin
  Result := True;
  { Silent installs still verify both inputs in PrepareToInstall. }
  if WizardSilent or (CurPageID <> OriginalPage.ID) then Exit;
  Error := RecoverInterruptedSetup;
  if Error = '' then Error := CheckOriginalFiles;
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
#if WebView2Bootstrap == "1"
    Result := 'Could not install Microsoft Edge WebView2 Runtime. Connect to the Internet and retry. Installer code ' + IntToStr(Status) + '.';
#else
    Result := 'Could not install the required WebView2 Runtime. Installer code ' + IntToStr(Status) + '.';
#endif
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
var
  FreeBytes, TotalBytes: Int64;
begin
  Result := RecoverInterruptedSetup;
  if Result <> '' then Exit;
#if HostOnly == "1"
  Result := CheckOriginalFiles;
  if Result <> '' then Exit;
#else
  ReuseInput[0] := MatchesInput(0, '{#ApkDigest}');
  ReuseInput[1] := MatchesInput(1, '{#ObbDigest}');
#endif
  if not GetSpaceOnDisk64(ExpandConstant('{tmp}'), FreeBytes, TotalBytes) or
     (FreeBytes < 402653184) then begin
    Result := 'DISK-001  Setup needs at least 384 MiB free in the temporary folder.';
    Exit;
  end;
  if IsWritableInstallDir then
    Result := EnsureWebView2Runtime
  else
    Result := 'Choose a folder your Windows account can write to. The game stores its data there.';
end;
