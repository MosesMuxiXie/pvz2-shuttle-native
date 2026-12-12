[CmdletBinding()]
param(
    [string] $SdkRoot = (Join-Path $PSScriptRoot 'deps\webview2-sdk'),
    [string] $OutputDirectory,
    [ValidateSet('x64','arm64')]
    [string] $Architecture = 'x64'
)

$ErrorActionPreference = 'Stop'
$version = '1.0.4370.26'
$expectedHash = '1C0DACAC84B70109B3FD42F90C53A0BA942ABC3A87590D7A4E0CCD86E4A06CF4'
$SdkRoot = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($SdkRoot)
if (!$OutputDirectory) {
    $subdir = if ($Architecture -eq 'arm64') { 'dist\arm64' } else { 'dist' }
    $OutputDirectory = Join-Path $PSScriptRoot $subdir
}
$OutputDirectory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)

$headers = Join-Path $SdkRoot 'build\native\include'
$loader = Join-Path $SdkRoot "build\native\$Architecture\WebView2LoaderStatic.lib"
if (!(Test-Path -LiteralPath (Join-Path $headers 'WebView2.h')) -or !(Test-Path -LiteralPath $loader)) {
    $package = Join-Path $PSScriptRoot 'deps\webview2-sdk.nupkg'
    if (!(Test-Path -LiteralPath $package)) {
        New-Item -ItemType Directory -Force (Split-Path $package) | Out-Null
        $source = "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$version/microsoft.web.webview2.$version.nupkg"
        Invoke-WebRequest -Uri $source -OutFile "$package.download"
        if ((Get-FileHash -LiteralPath "$package.download" -Algorithm SHA256).Hash -ne $expectedHash) {
            throw "Unexpected WebView2 SDK $version download hash."
        }
        Move-Item -LiteralPath "$package.download" -Destination $package
    }
    if ((Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash -ne $expectedHash) {
        throw "Unexpected WebView2 SDK $version package hash."
    }
    $archive = Join-Path ([IO.Path]::GetTempPath()) ("shuttle-webview2-{0}.zip" -f [guid]::NewGuid())
    try {
        Copy-Item -LiteralPath $package -Destination $archive
        Expand-Archive -LiteralPath $archive -DestinationPath $SdkRoot -Force
    } finally {
        Remove-Item -LiteralPath $archive -ErrorAction SilentlyContinue
    }
}

if (!(Get-Command cl.exe -ErrorAction SilentlyContinue) -or $env:VSCMD_ARG_TGT_ARCH -ne $Architecture) {
    $vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere)) {
        throw 'Install Visual Studio Build Tools with the C++ desktop workload and a Windows SDK.'
    }
    $component = if ($Architecture -eq 'arm64') { 'Microsoft.VisualStudio.Component.VC.Tools.ARM64' } else { 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64' }
    $installation = & $vswhere -latest -products '*' -requires $component -property installationPath
    if (!$installation) {
        throw "No Visual Studio installation with the $Architecture C++ build tools was found."
    }
    $target = if ($Architecture -eq 'x64') { 'amd64' } else { 'arm64' }
    $hostArch = if ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq 'Arm64') { 'arm64' } else { 'amd64' }
    & (Join-Path $installation 'Common7\Tools\Launch-VsDevShell.ps1') -Arch $target -HostArch $hostArch -SkipAutomaticLocation
}

New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
Push-Location -LiteralPath $PSScriptRoot
try {
    $compilerArgs = @(
        '/nologo', '/LD', '/std:c++17', '/EHsc', '/MT', '/O2', '/W4', '/WX', '/utf-8',
        '/DUNICODE', '/D_UNICODE', '/DNOMINMAX', '/DWIN32_LEAN_AND_MEAN', '/DSHUTTLE_CONSENT_BUILD',
        "/external:I$headers", '/external:W0', "/Fo$OutputDirectory\\",
        'shuttle-consent.cpp', 'shuttle-launcher.cpp', '/link', "/MACHINE:$Architecture", '/INCREMENTAL:NO',
        "/OUT:$OutputDirectory\shuttle-consent.dll", "/IMPLIB:$OutputDirectory\shuttle-consent.lib", $loader,
        'ole32.lib', 'shell32.lib', 'shlwapi.lib', 'user32.lib', 'gdi32.lib', 'advapi32.lib', 'version.lib', 'winhttp.lib', 'bcrypt.lib'
    )
    & cl.exe @compilerArgs
    if ($LASTEXITCODE) { throw "Consent host compilation failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
