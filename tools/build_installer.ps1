# Builds the native Windows installer from the CMake staging folder.
#
#   powershell -ExecutionPolicy Bypass -File tools\build_installer.ps1
#   powershell ... -Staging dist\native-dev -Version 26.10.1
#
# The script never compiles a Python artifact: the only input is the staging folder that
# tools/build_native_windows.ps1 produced. Every precondition is checked before ISCC runs,
# and the setup file is verified afterwards, so a failed build cannot look like success.
[CmdletBinding()]
param(
    [string]$Staging = "dist\native-dev",
    [string]$Version = "26.10.1",
    [string]$OutDir = "build\installer"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

function Resolve-FullPath([string]$path) {
    if ([System.IO.Path]::IsPathRooted($path)) { return [System.IO.Path]::GetFullPath($path) }
    return [System.IO.Path]::GetFullPath((Join-Path $root $path))
}

function Find-Iscc {
    $command = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"),
        "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
        "C:\Program Files\Inno Setup 6\ISCC.exe"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) { return $candidate }
    }
    throw "ISCC.exe not found. Install Inno Setup 6 (winget install JRSoftware.InnoSetup) or pass nothing and add it to PATH."
}

$stagingPath = Resolve-FullPath $Staging
$outPath = Resolve-FullPath $OutDir
$script = Join-Path $root "installer\PvZ2SHUTTLE-native.iss"

if (-not (Test-Path $script)) { throw "installer script missing: $script" }

$required = @(
    "PvZ2SHUTTLE.exe",
    "content\plants.json",
    "content\levels\frontyard_1.json",
    "licenses\SDL3.txt",
    "LICENSE"
)
foreach ($relative in $required) {
    $full = Join-Path $stagingPath $relative
    if (-not (Test-Path $full)) {
        throw "staging is incomplete ($relative missing). Run tools\build_native_windows.ps1 first."
    }
}
if (Test-Path (Join-Path $stagingPath "bin")) {
    throw "staging contains a bin\ folder; the native layout keeps the runtime next to the exe"
}
$pythonLeftovers = Get-ChildItem $stagingPath -Recurse -File -Include *.pyd, python*.dll -ErrorAction SilentlyContinue
if ($pythonLeftovers) {
    throw "staging contains Python artifacts: $($pythonLeftovers[0].FullName)"
}

$iscc = Find-Iscc
New-Item -ItemType Directory -Force -Path $outPath | Out-Null

Write-Host "ISCC     : $iscc"
Write-Host "staging  : $stagingPath"
Write-Host "output   : $outPath"

& $iscc "/DStaging=$stagingPath" "/DAppVersion=$Version" "/O$outPath" $script
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }

$setup = Join-Path $outPath "PvZ2SHUTTLE-native-$Version-setup.exe"
if (-not (Test-Path $setup)) { throw "ISCC reported success but $setup is missing" }
$info = Get-Item $setup
if ($info.Length -lt 1MB) { throw "setup is suspiciously small: $($info.Length) bytes" }

$hash = (Get-FileHash $setup -Algorithm SHA256).Hash
Write-Host "setup    : $setup"
Write-Host "bytes    : $($info.Length)"
Write-Host "sha256   : $hash"
