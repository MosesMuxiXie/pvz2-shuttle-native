# Package a configured x64 Release build with the public runtime assets.
[CmdletBinding()]
param(
    [string]$BuildDirectory = 'build/native',
    [ValidatePattern('^rc\.[1-9][0-9]*$')]
    [string]$Candidate
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$build = [IO.Path]::GetFullPath($BuildDirectory, $repo)
$cache = Join-Path $build 'CMakeCache.txt'
$cmake = ((Select-String -LiteralPath $cache -Pattern '^CMAKE_COMMAND:INTERNAL=' -List).Line -split '=', 2)[1]
$source = Get-Content -LiteralPath (Join-Path $repo 'native/CMakeLists.txt') -Raw
$version = [regex]::Match($source, 'project\(PvZ2SHUTTLE VERSION ([\d.]+)').Groups[1].Value
$releaseLabel = if ($Candidate) { "$version-$Candidate" } else { $version }
$exe = Join-Path $build 'Release/PvZ2SHUTTLE.exe'

function Invoke-Checked([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path -Leaf $Command) exited $LASTEXITCODE" }
}

$versionText = Invoke-Checked $exe @('--version')
if (-not $version -or $versionText[0] -ne "PvZ2SHUTTLE $version") {
    throw 'Build the current native Release target before packaging.'
}

$inno = (Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source
if (-not $inno) {
    $inno = @(
        "$env:LOCALAPPDATA/Programs/Inno Setup 6/ISCC.exe"
        "${env:ProgramFiles(x86)}/Inno Setup 6/ISCC.exe"
        "$env:ProgramFiles/Inno Setup 6/ISCC.exe"
    ) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
}
if (-not $inno) { throw 'Inno Setup 6 compiler (ISCC.exe) was not found.' }

$work = Join-Path $repo 'build/windows-release-input'
$fontCache = Join-Path $work 'noto-font'
$stage = Join-Path $work ("stage-" + [guid]::NewGuid().ToString('N'))
$dist = Join-Path $repo "dist/reimagined-$releaseLabel"
New-Item -ItemType Directory -Force -Path $fontCache, $stage, $dist | Out-Null

Invoke-Checked $cmake @('--install', $build, '--config', 'Release', '--component', 'ShuttleRuntime', '--prefix', $stage)
$assets = Join-Path $stage 'assets'
$audio = Join-Path $assets 'audio'
$worlds = Get-Content -LiteralPath (Join-Path $stage 'content/worlds.json') -Raw | ConvertFrom-Json
$tracks = @($worlds | ForEach-Object { "$($_.id)_loop.ogg" }) +
    @('menu.ogg', 'chinesegarden_map.ogg', 'victory.ogg', 'defeat.ogg')
foreach ($track in $tracks) {
    if (-not (Test-Path -LiteralPath (Join-Path $audio $track) -PathType Leaf)) {
        throw "Missing bundled track $track"
    }
}
$effects = Get-Content -LiteralPath (Join-Path $audio 'audio_report.json') -Raw | ConvertFrom-Json
$audioAudit = Invoke-Checked (Join-Path $stage 'PvZ2SHUTTLE.exe') @('--audio-audit', $assets) | ConvertFrom-Json
if ($audioAudit.bgm -ne $tracks.Count -or $audioAudit.sfx -ne $effects.Count -or
    $audioAudit.decoded -ne $audioAudit.sounds -or $audioAudit.missing.Count -ne 0) {
    throw 'Bundled audio audit failed.'
}
Write-Host "Bundled audio: $($audioAudit.bgm) tracks, $($audioAudit.sfx) effects"
$fonts = Join-Path $stage 'assets/ui'
$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Path $fonts, $licenses -Force | Out-Null

$upstream = 'https://raw.githubusercontent.com/notofonts/noto-cjk/f8d157532fbfaeda587e826d4cd5b21a49186f7c/Sans'
function Copy-VerifiedFontFile([string]$RelativeSource, [string]$Target, [string]$Sha256) {
    $local = Join-Path $fontCache (Split-Path -Leaf $Target)
    if (-not (Test-Path -LiteralPath $local) -or (Get-FileHash -LiteralPath $local).Hash -ne $Sha256) {
        Invoke-Checked curl.exe @('--fail', '--location', '--silent', '--show-error', '--retry', '2',
            '--connect-timeout', '12', '--max-time', '120', "$upstream/$RelativeSource", '--output', $local)
    }
    if ((Get-FileHash -LiteralPath $local).Hash -ne $Sha256) { throw "Checksum mismatch for $RelativeSource" }
    Copy-Item -LiteralPath $local -Destination $Target
}

# FreeType reads the font's format from its contents. Keep the filename the views already look up.
Copy-VerifiedFontFile 'OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf' (Join-Path $fonts 'font_zh.ttc') `
    '2C76254F6FC379FDDFCE0A7E84FB5385BB135D3E399294F6EEB6680D0365B74B'
Copy-VerifiedFontFile 'LICENSE' (Join-Path $licenses 'NotoSansCJK-OFL.txt') `
    '6A73F9541C2DE74158C0E7CF6B0A58EF774F5A780BF191F2D7EC9CC53EFE2BF2'
Copy-Item -LiteralPath (Join-Path $stage 'content/visuals/reimagined-home.png') `
    -Destination (Join-Path $fonts 'launcher.png')

$dependencyNotices = @{
    'nlohmann-json.txt' = '_deps/json-src/LICENSE.MIT'
    'SDL.txt' = '_deps/sdl3-src/LICENSE.txt'
    'SDL-image.txt' = '_deps/sdl3_image-src/LICENSE.txt'
    'FreeType.txt' = '_deps/freetype-src/docs/FTL.TXT'
    'minimp3.txt' = (Join-Path $repo 'native/third_party/minimp3.LICENSE')
}
foreach ($name in $dependencyNotices.Keys) {
    $path = [IO.Path]::GetFullPath($dependencyNotices[$name], $build)
    Copy-Item -LiteralPath $path -Destination (Join-Path $licenses $name)
}

$portable = Join-Path $dist "PvZ2SHUTTLE-Reimagined-$releaseLabel-win64.zip"
$setup = Join-Path $dist "PvZ2SHUTTLE-Reimagined-Setup-$releaseLabel-win64.exe"
if (Test-Path -LiteralPath $portable) { Remove-Item -LiteralPath $portable }
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $portable, 'Optimal', $false)
Invoke-Checked $inno @('/Qp', "/O$dist", "/DReleaseVersion=$version", "/DReleaseLabel=$releaseLabel", "/DReleaseStage=$stage",
    (Join-Path $repo 'installer/PvZ2SHUTTLE-Reimagined.iss'))

$checksums = foreach ($file in $setup, $portable) {
    $hash = (Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant()
    "$hash  $(Split-Path -Leaf $file)"
}
$checksums | Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding utf8NoBOM
Write-Host "Packages: $dist"
Write-Host "Staging directory: $stage"
