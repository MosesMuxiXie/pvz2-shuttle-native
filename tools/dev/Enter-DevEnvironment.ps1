# Dot-source this file: . ./tools/dev/Enter-DevEnvironment.ps1
param([string]$ConfigPath = $env:PVZ_DEV_CONFIG)
$ErrorActionPreference = 'Stop'
if (-not $ConfigPath) {
    $ConfigPath = Join-Path ([Environment]::GetFolderPath('UserProfile')) '.codex/tools/pvz-shuttle/environment.json'
}
$config = Get-Content -LiteralPath $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
if ($config.SchemaVersion -ne 1) { throw 'Unsupported developer environment schema' }
$directories = @(
    (Split-Path $config.Tools.Adb), (Split-Path $config.Tools.ProcDump),
    (Split-Path $config.Tools.CMake), (Split-Path $config.Tools.Python),
    (Join-Path $config.Tools.JavaHome 'bin')
)
if ($config.Tools.Cdb) { $directories += Split-Path $config.Tools.Cdb }
foreach ($directory in $directories) {
    if (-not (Test-Path -LiteralPath $directory -PathType Container)) { throw "Missing tool directory: $directory" }
}
$env:PVZ_DEV_CONFIG = (Resolve-Path -LiteralPath $ConfigPath).Path
$env:PATH = (($directories + ($env:PATH -split ';')) | Select-Object -Unique) -join ';'
$env:PVZ_ADB = $config.Tools.Adb
$env:PVZ_PROCDUMP = $config.Tools.ProcDump
$env:PVZ_ANDROID_SERIAL = $config.Android.Serial
$env:ANDROID_SERIAL = $config.Android.Serial
$env:JAVA_HOME = $config.Tools.JavaHome
$env:GHIDRA_INSTALL_DIR = $config.Tools.GhidraHome
if ($config.Reference.PackagesSha256 -and $config.Reference.DecoderSha256) {
    $env:PVZ_WAVE_BLOB_SHA256 = $config.Reference.PackagesSha256
    $env:PVZ_WAVE_DECODER_SHA256 = $config.Reference.DecoderSha256
}
$env:PVZ_REFERENCE_BASELINE = $config.Reference.BaselineId
Write-Output "PvZ developer environment loaded; Android target: $env:ANDROID_SERIAL"
