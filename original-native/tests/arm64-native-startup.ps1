param(
    [Parameter(Mandatory)][string]$Install,
    [Parameter(Mandatory)][string]$HostPath,
    [int]$ObserveSeconds = 60,
    [int]$TimeoutSeconds = 600
)

$ErrorActionPreference = 'Stop'
$architecture = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture
if ($architecture -ne [System.Runtime.InteropServices.Architecture]::Arm64) {
    throw "Expected a native ARM64 runner, found $architecture."
}
if (Test-Path -LiteralPath $Install) { throw 'Use a fresh test installation directory.' }
if (!(Test-Path -LiteralPath $HostPath -PathType Leaf)) { throw 'The r10 ARM64 host was not built.' }

$machine = (Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Architecture)
if ($machine -ne 12) { throw "Expected an ARM64 processor, found architecture code $machine." }

$installFull = [IO.Path]::GetFullPath($Install)
./original-native/tests/install-r9.ps1 -Install $installFull
$installerPath = Join-Path $env:RUNNER_TEMP 'r9-input.exe'
if (Test-Path -LiteralPath $installerPath) { Remove-Item -LiteralPath $installerPath }

$hostExePath = Join-Path $installFull 'shuttle-window.exe'
Copy-Item -LiteralPath $HostPath -Destination $hostExePath
$reader = [IO.BinaryReader]::new([IO.File]::OpenRead($hostExePath))
try {
    $reader.BaseStream.Position = 0x3c
    $reader.BaseStream.Position = $reader.ReadUInt32()
    if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0xAA64) {
        throw 'The candidate host is not a PE ARM64 binary.'
    }
} finally { $reader.Dispose() }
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
    if ($output -match 'undefined instruction|translated in') { throw 'The native ARM64 run reported an instruction or translation failure.' }
    if ((Get-FileHash -LiteralPath $hostExePath -Algorithm SHA256).Hash -ne $hostHash) { throw 'The installed host changed during startup.' }
    if ((Test-Path -LiteralPath $cache -PathType Container) -and (Get-ChildItem -LiteralPath $cache -Force)) {
        throw 'The native ARM64 run unexpectedly created translation cache files.'
    }

    $cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name) -replace '[\r\n]+', ' '
    "Native ARM64 startup passed. CPU=$cpu FirstFrameSeconds=$([math]::Round($timer.Elapsed.TotalSeconds, 1)) ObservationSeconds=$ObserveSeconds HostSHA256=$hostHash"
} finally {
    if (!$process.HasExited) { Stop-Process -Id $process.Id -Force }
    Remove-Item Env:TL_PVZ2_CDN -ErrorAction SilentlyContinue
    Remove-Item Env:TL_X64_OPT -ErrorAction SilentlyContinue
}
