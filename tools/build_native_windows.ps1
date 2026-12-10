<#
.SYNOPSIS
  Builds the native Windows client and stages a release package from CMake targets.

.DESCRIPTION
  The legacy build_exe.ps1 packaged a Python/pygame build; this script never touches
  it. It configures the CMake desktop build (Release, PVZ_ENABLE_DESKTOP=ON), builds
  only the native target, installs it into a clean staging directory, verifies that
  the staged executable matches the build output, and optionally writes a portable
  ZIP that a player can unpack and double-click.

  The staged tree is development material: the replica is not finished, so the ZIP
  name carries a -dev marker and the package is not a release.

.PARAMETER BuildDir
  CMake build tree. Default: build\desktop.

.PARAMETER StageDir
  Staging directory. Default: dist\native-dev.

.PARAMETER Zip
  Optional ZIP path written from the staging directory.

.PARAMETER Configure
  Re-run the CMake configure step even when the build tree already exists.
#>
[CmdletBinding()]
param(
    [string]$BuildDir = "",
    [string]$StageDir = "",
    [string]$Zip = "",
    [switch]$Configure,
    [switch]$CheckStage,
    [switch]$CheckZip
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

function Test-Wildcard([string]$value) {
    foreach ($mark in @('*', '?', '[', ']')) {
        if ($value.Contains($mark)) { return $true }
    }
    return $false
}

function Assert-NoReparse([string]$full) {
    # Walk every existing prefix of the candidate and refuse to touch anything that resolves
    # through a junction or symbolic link: the guard reasons about text, the file system does
    # not. The walk starts at the candidate itself, so a directory that does not exist yet is
    # still rejected when any ancestor above it is a link.
    $probe = $full
    while (-not [string]::IsNullOrWhiteSpace($probe)) {
        if (Test-Path -LiteralPath $probe) {
            $item = Get-Item -LiteralPath $probe -Force
            if ($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) {
                throw "refusing to use a path through a reparse point: $probe"
            }
        }
        $parent = [System.IO.Path]::GetDirectoryName($probe)
        if ($parent -eq $probe) { break }
        $probe = $parent
    }
}

function Resolve-StageDir([string]$wanted, [string]$repo, [string]$build) {
    # The staging directory is deleted recursively before every install, so it gets the
    # same treatment as any other destructive target: it must be a path this script
    # created the right to remove. Anything shallow, unrelated to the repository, equal to
    # a directory the build also writes, or overlapping the build directory is refused
    # instead of being repaired.
    if ([string]::IsNullOrWhiteSpace($wanted)) { throw "the staging directory is empty" }
    if (Test-Wildcard $wanted) { throw "refusing to stage into a wildcard path: $wanted" }
    $full = [System.IO.Path]::GetFullPath($wanted).TrimEnd('\', '/')
    $repoFull = [System.IO.Path]::GetFullPath($repo).TrimEnd('\', '/')
    $buildFull = if ([string]::IsNullOrWhiteSpace($build)) { "" } else { [System.IO.Path]::GetFullPath($build).TrimEnd('\', '/') }
    if ([string]::IsNullOrWhiteSpace($full)) { throw "the staging directory is empty" }
    $rootOfVolume = [System.IO.Path]::GetPathRoot($full)
    if ($full -eq $rootOfVolume.TrimEnd('\', '/')) { throw "refusing to stage into a drive root: $full" }
    if ($full.Equals($repoFull, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "refusing to stage into the repository root: $full"
    }
    $segments = @($full.Substring($rootOfVolume.Length) -split '[\\/]' | Where-Object { $_ -ne '' })
    if ($segments.Count -lt 3) { throw "refusing to stage into a shallow path: $full" }
    $allowed = @("dist", "build")
    $inside = $full.StartsWith($repoFull + "\", [System.StringComparison]::OrdinalIgnoreCase)
    if (-not $inside) { throw "refusing to stage outside the repository: $full" }
    $relative = $full.Substring($repoFull.Length + 1)
    $firstSegment = ($relative -split '[\\/]')[0]
    if ($allowed -notcontains $firstSegment) {
        throw "refusing to stage outside dist\ or build\: $full"
    }
    # dist\ and build\ themselves hold build output and archives; only their children are
    # staging candidates.
    if ($relative.Equals("dist", [System.StringComparison]::OrdinalIgnoreCase) -or
        $relative.Equals("build", [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "refusing to stage into the $relative root: $full"
    }
    foreach ($guard in @("native", "content", "tools", "docs", "installer")) {
        if ($relative.Equals($guard, [System.StringComparison]::OrdinalIgnoreCase) -or
            $relative.StartsWith($guard + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "refusing to stage over $guard\: $full"
        }
    }
    if ($buildFull) {
        if ($full.Equals($buildFull, [System.StringComparison]::OrdinalIgnoreCase) -or
            $full.StartsWith($buildFull + "\", [System.StringComparison]::OrdinalIgnoreCase) -or
            $buildFull.StartsWith($full + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "refusing to stage over the build directory: $full"
        }
    }
    Assert-NoReparse $full
    return $full
}

function Resolve-ZipPath([string]$wanted, [string]$repo, [string]$stage, [string]$build) {
    # The archive is written at the very end, after the staging tree exists, but its target
    # is decided here so a bad path fails before cmake configures, builds or deletes
    # anything. An empty request means "no archive" and stays empty.
    if ([string]::IsNullOrWhiteSpace($wanted)) { return "" }
    if (Test-Wildcard $wanted) { throw "refusing to write a wildcard archive path: $wanted" }
    $full = if ([System.IO.Path]::IsPathRooted($wanted)) {
        [System.IO.Path]::GetFullPath($wanted)
    } else {
        [System.IO.Path]::GetFullPath((Join-Path $repo $wanted))
    }
    $repoFull = [System.IO.Path]::GetFullPath($repo).TrimEnd('\', '/')
    $stageFull = if ([string]::IsNullOrWhiteSpace($stage)) { "" } else { [System.IO.Path]::GetFullPath($stage).TrimEnd('\', '/') }
    $buildFull = if ([string]::IsNullOrWhiteSpace($build)) { "" } else { [System.IO.Path]::GetFullPath($build).TrimEnd('\', '/') }
    $inside = $full.StartsWith($repoFull + "\", [System.StringComparison]::OrdinalIgnoreCase)
    if (-not $inside) { throw "refusing to write the archive outside the repository: $full" }
    $relative = $full.Substring($repoFull.Length + 1)
    $firstSegment = ($relative -split '[\\/]')[0]
    if (@("dist", "build") -notcontains $firstSegment) {
        throw "refusing to write the archive outside dist\ or build\: $full"
    }
    if ($relative.Equals("dist", [System.StringComparison]::OrdinalIgnoreCase) -or
        $relative.Equals("build", [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "refusing to write the archive into the $relative root: $full"
    }
    if ($stageFull) {
        if ($full.Equals($stageFull, [System.StringComparison]::OrdinalIgnoreCase) -or
            $full.StartsWith($stageFull + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "refusing to write the archive over the staging tree: $full"
        }
        # The reverse containment matters just as much: an archive that is an ancestor of the
        # staging tree cannot become a file without colliding with the tree it must hold.
        if ($stageFull.StartsWith($full + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "refusing to write the archive over an ancestor of the staging tree: $full"
        }
    }
    if ($buildFull) {
        if ($full.Equals($buildFull, [System.StringComparison]::OrdinalIgnoreCase) -or
            $full.StartsWith($buildFull + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "refusing to write the archive inside the build tree: $full"
        }
        if ($buildFull.StartsWith($full + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "refusing to write the archive over an ancestor of the build tree: $full"
        }
    }
    if (-not $full.EndsWith(".zip", [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "refusing to write an archive that is not a .zip file: $full"
    }
    if (Test-Path -LiteralPath $full -PathType Container) {
        throw "refusing to write the archive over a directory: $full"
    }
    # Unconditional: the parent may not exist yet, but any existing ancestor can still be a
    # junction, and writing through it would escape the directory this guard just approved.
    Assert-NoReparse $full
    return $full
}

if ([string]::IsNullOrWhiteSpace($BuildDir)) { $BuildDir = Join-Path $root "build\desktop" }
if ([string]::IsNullOrWhiteSpace($StageDir)) { $StageDir = Join-Path $root "dist\native-dev" }
$BuildDir = [System.IO.Path]::GetFullPath($BuildDir)
$StageDir = Resolve-StageDir $StageDir $root $BuildDir
$ZipPath = Resolve-ZipPath $Zip $root $StageDir $BuildDir
if ($CheckStage -or $CheckZip) {
    # Validation only: print the paths that would be used and stop before cmake runs.
    Write-Output $StageDir
    if (-not [string]::IsNullOrWhiteSpace($ZipPath)) { Write-Output $ZipPath }
    return
}

$cmake = $null
foreach ($candidate in @(
        (Join-Path ${env:ProgramFiles} "CMake\bin\cmake.exe"),
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe")) {
    if (Test-Path $candidate) { $cmake = $candidate; break }
}
if (-not $cmake) {
    $command = Get-Command cmake -ErrorAction SilentlyContinue
    if ($command) { $cmake = $command.Source }
}
if (-not $cmake) { throw "cmake was not found; install CMake 3.24 or newer" }

if ($Configure -or -not (Test-Path (Join-Path $BuildDir "CMakeCache.txt"))) {
    & $cmake -S (Join-Path $root "native") -B $BuildDir -DPVZ_ENABLE_DESKTOP=ON -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
}

& $cmake --build $BuildDir --config Release --target PvZ2SHUTTLE
if ($LASTEXITCODE -ne 0) { throw "the native client did not build" }

# A multi-config generator writes Release\, a single-config one (Ninja, Makefiles)
# writes next to the cache. Both are legitimate build outputs, so try both.
$built = Join-Path $BuildDir "Release\PvZ2SHUTTLE.exe"
if (-not (Test-Path $built)) { $built = Join-Path $BuildDir "PvZ2SHUTTLE.exe" }
if (-not (Test-Path $built)) { throw "the build produced no PvZ2SHUTTLE.exe" }

if (Test-Path -LiteralPath $StageDir) { Remove-Item -LiteralPath $StageDir -Recurse -Force }
& $cmake --install $BuildDir --config Release --prefix $StageDir
if ($LASTEXITCODE -ne 0) { throw "cmake --install failed" }

foreach ($required in @("PvZ2SHUTTLE.exe", "content\plants.json", "content\levels\frontyard_1.json", "licenses\SDL3.txt", "LICENSE")) {
    if (-not (Test-Path (Join-Path $StageDir $required))) {
        throw "the staged package is missing $required"
    }
}
if (Test-Path (Join-Path $StageDir "bin")) { throw "the staged package still contains bin\" }

$stagedHash = (Get-FileHash (Join-Path $StageDir "PvZ2SHUTTLE.exe") -Algorithm SHA256).Hash
$builtHash = (Get-FileHash $built -Algorithm SHA256).Hash
if ($stagedHash -ne $builtHash) { throw "the staged executable is not the build output" }

if (-not [string]::IsNullOrWhiteSpace($ZipPath)) {
    # Resolve-ZipPath already refused every target this script may not write; from here on
    # only the validated absolute path is used.
    $parent = Split-Path -Parent $ZipPath
    if ($parent -and -not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    if (Test-Path -LiteralPath $ZipPath) { Remove-Item -LiteralPath $ZipPath -Force }
    $entries = Get-ChildItem -LiteralPath $StageDir -Force | Select-Object -ExpandProperty FullName
    Compress-Archive -LiteralPath $entries -DestinationPath $ZipPath -CompressionLevel Optimal
    Write-Host "portable zip: $ZipPath"
}

$runtime = Get-ChildItem -LiteralPath $StageDir -Filter "*.dll" | Select-Object -ExpandProperty Name
$count = (Get-ChildItem -LiteralPath $StageDir -Recurse -File).Count
Write-Host "staged: $StageDir"
Write-Host "files: $count"
Write-Host "runtime: $($runtime -join ', ')"
Write-Host "exe sha256: $stagedHash"
Write-Host "note: development package, replica content is incomplete"
