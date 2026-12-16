param(
    [Parameter(Mandatory)][string]$Install,
    [string]$HostPath,
    [string]$OfflineInstallerDirectory,
    [int]$ObserveSeconds = 60,
    [int]$TimeoutSeconds = 600
)

$ErrorActionPreference = 'Stop'
$architecture = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture
if ($architecture -ne [System.Runtime.InteropServices.Architecture]::Arm64) {
    throw "Expected a native ARM64 runner, found $architecture."
}
if (Test-Path -LiteralPath $Install) { throw 'Use a fresh test installation directory.' }
if ([string]::IsNullOrWhiteSpace($OfflineInstallerDirectory) -eq [string]::IsNullOrWhiteSpace($HostPath)) {
    throw 'Supply one offline installer directory or one host built on another runner.'
}

$machine = (Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Architecture)
if ($machine -ne 12) { throw "Expected an ARM64 processor, found architecture code $machine." }

$installFull = [IO.Path]::GetFullPath($Install)
if ($OfflineInstallerDirectory) {
    $packageDir = [IO.Path]::GetFullPath($OfflineInstallerDirectory)
    $sumFile = Join-Path $packageDir 'SHA256SUMS.txt'
    if (!(Test-Path -LiteralPath $sumFile -PathType Leaf)) { throw 'The offline package hash list is missing.' }
    $expected = @{}
    foreach ($line in Get-Content -LiteralPath $sumFile) {
        if ($line -notmatch '^([0-9a-fA-F]{64})\s+(.+)$') { throw 'The offline package hash list is malformed.' }
        $expected[$Matches[2].TrimStart('*')] = $Matches[1].ToLowerInvariant()
    }
    $assets = @(Get-ChildItem -LiteralPath $packageDir -File | Where-Object Name -ne 'SHA256SUMS.txt')
    if ($expected.Count -ne $assets.Count -or $assets.Count -lt 3) { throw 'The offline package is missing installer volumes.' }
    foreach ($asset in $assets) {
        if (!$expected.ContainsKey($asset.Name)) { throw "Unlisted offline installer component: $($asset.Name)" }
        if ((Get-FileHash -LiteralPath $asset.FullName -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected[$asset.Name]) {
            throw "Offline installer component hash mismatch: $($asset.Name)"
        }
    }
    $setups = @($assets | Where-Object Name -Like '*Offline-Complete-Setup-26.11.1-Windows-arm64.exe')
    if ($setups.Count -ne 1 -or @($assets | Where-Object Extension -eq '.bin').Count -lt 2) {
        throw 'Expected one complete offline ARM64 setup and its data volumes.'
    }
    $setupLog = Join-Path $env:RUNNER_TEMP 'r10-arm64-offline-setup.log'
    $arguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /DIR="' + $installFull + '" /LOG="' + $setupLog + '"'
    $setupProcess = Start-Process -FilePath $setups[0].FullName -ArgumentList $arguments -WorkingDirectory $packageDir -WindowStyle Hidden -Wait -PassThru
    if ($setupProcess.ExitCode -ne 0) {
        if (Test-Path -LiteralPath $setupLog) { Get-Content -LiteralPath $setupLog -Tail 30 }
        throw "The full offline ARM64 installer exited with $($setupProcess.ExitCode)."
    }
} else {
    if (!(Test-Path -LiteralPath $HostPath -PathType Leaf)) { throw 'The r10 ARM64 host was not built.' }
    ./original-native/tests/install-r9.ps1 -Install $installFull
    $referenceInstaller = Join-Path $env:RUNNER_TEMP 'r9-input.exe'
    if (Test-Path -LiteralPath $referenceInstaller) { Remove-Item -LiteralPath $referenceInstaller }
    $referenceHost = Join-Path $installFull 'shuttle-window.exe'
    Copy-Item -LiteralPath $HostPath -Destination $referenceHost
}

$expectedGameFiles = @{
    'shuttle.apk' = '003f08210bbe737ffa5315dda2d5b8aed836aa59ebd52ada0dfa5c9dcedc716a'
    'game-data/sdcard/Android/obb/com.ea.game.pvz2_shu/main.460.com.ea.game.pvz2_shu.obb' = '93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be'
}
foreach ($relativePath in $expectedGameFiles.Keys) {
    $path = Join-Path $installFull $relativePath
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Installed game file is missing: $relativePath" }
    if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $expectedGameFiles[$relativePath]) {
        throw "Installed game file hash mismatch: $relativePath"
    }
}

$hostExePath = Join-Path $installFull 'shuttle-window.exe'
function Assert-Arm64PE([string]$Path) {
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        $reader.BaseStream.Position = 0x3c
        $reader.BaseStream.Position = $reader.ReadUInt32()
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0xAA64) {
            throw "Expected a PE ARM64 binary: $([IO.Path]::GetFileName($Path))"
        }
    } finally { $reader.Dispose() }
}
foreach ($binary in @('shuttle-window.exe', 'ShuttleNative.exe', 'shuttle-consent.dll')) {
    $path = Join-Path $installFull $binary
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Installed ARM64 component is missing: $binary" }
    Assert-Arm64PE $path
}
$hostHash = (Get-FileHash -LiteralPath $hostExePath -Algorithm SHA256).Hash

$cache = Join-Path $installFull 'game-data/translated'
if ((Test-Path -LiteralPath $cache -PathType Container) -and (Get-ChildItem -LiteralPath $cache -Force)) {
    throw 'Expected an empty translation cache in a fresh ARM64 installation.'
}

$stdout = Join-Path $installFull 'r10-arm64.stdout.log'
$stderr = Join-Path $installFull 'r10-arm64.stderr.log'
$env:TL_PVZ2_CDN = 'offline'
$env:TL_X64_OPT = '0'
$timer = [Diagnostics.Stopwatch]::StartNew()
$process = Start-Process -FilePath $hostExePath -WorkingDirectory $installFull -ArgumentList 'shuttle.apk game-data libEGL.dll libGLESv2.dll' -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
try {
    $firstFrame = $false
    while ($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
        Start-Sleep -Seconds 2
        $process.Refresh()
        if ($process.HasExited) { throw "Native game host exited with $($process.ExitCode)." }

        $output = ''
        if (Test-Path -LiteralPath $stdout) { $output += Get-Content -LiteralPath $stdout -Raw }
        if (Test-Path -LiteralPath $stderr) { $output += Get-Content -LiteralPath $stderr -Raw }
        if ($output -match 'undefined instruction|display startup failed|shuttle: startup failed|(?m)^\s*\r?\n\s*\r?\n') {
            throw 'The native ARM64 host logged a startup failure or repeated blank lines.'
        }
        if ($output -match 'shuttle: first frame presented') { $firstFrame = $true; break }
    }
    if (!$firstFrame) { throw "No first frame within $TimeoutSeconds seconds." }

    Start-Sleep -Seconds $ObserveSeconds
    $process.Refresh()
    if ($process.HasExited) { throw 'The native game host exited during the startup observation.' }

    $output = [string](Get-Content -LiteralPath $stdout -Raw) + [string](Get-Content -LiteralPath $stderr -Raw)
    if ($output -notmatch 'AGE_GATE_SHOWN|NOTICE_SHOWN') { throw 'No first-run form event was reported.' }
    $diagnosticChecks = @(
        'SHUTTLE diagnostics-2 Windows session started',
        'environment=architecture:arm64',
        'environment=cpu_features arm_v8=',
        'stage=02-environment status=ok',
        'stage=03-inputs status=ready',
        'stage=07-memory-runtime status=ok',
        'stage=08-translation-runtime status=not-applicable strategy=native-arm64',
        'stage=14-first-frame status=ok',
        'telemetry=runtime'
    )
    foreach ($pattern in $diagnosticChecks) {
        if ($output -notmatch $pattern) { throw "Missing ARM64 startup diagnostic field '$pattern'." }
    }
    if ($output -match 'undefined instruction|translated in') { throw 'The native ARM64 run reported an instruction or translation failure.' }
    if ((Get-FileHash -LiteralPath $hostExePath -Algorithm SHA256).Hash -ne $hostHash) { throw 'The installed host changed during startup.' }
    if ((Test-Path -LiteralPath $cache -PathType Container) -and (Get-ChildItem -LiteralPath $cache -Force)) {
        throw 'The native ARM64 run unexpectedly created translation cache files.'
    }

    $cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name) -replace '[\r\n]+', ' '
    $source = if ($OfflineInstallerDirectory) { 'complete-offline-installer' } else { 'cross-runner-host' }
    "Native ARM64 startup passed. Source=$source CPU=$cpu FirstFrameSeconds=$([math]::Round($timer.Elapsed.TotalSeconds, 1)) ObservationSeconds=$ObserveSeconds HostSHA256=$hostHash"
} finally {
    if (!$process.HasExited) { Stop-Process -Id $process.Id -Force }
    Remove-Item Env:TL_PVZ2_CDN -ErrorAction SilentlyContinue
    Remove-Item Env:TL_X64_OPT -ErrorAction SilentlyContinue
}
