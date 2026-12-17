param(
    [Parameter(Mandatory)][ValidateSet('build','load')][string]$Mode,
    [Parameter(Mandatory)][string]$Install,
    [Parameter(Mandatory)][string]$Bundle,
    [int]$WatchSeconds = 305
)
$ErrorActionPreference = 'Stop'
$cache = Join-Path $Install 'game-data/translated'
$hostName = 'shuttle-window.exe'
$runtime = @('libEGL.dll','libGLESv2.dll','shuttle-consent.dll','libLLVM-23.dll','libffi-8.dll',
             'libzstd.dll','libxml2-16.dll','zlib1.dll','libc++.dll','libiconv-2.dll','libwinpthread-1.dll')
$consumer = $Mode -eq 'load'
function Get-ModuleFiles([string]$Folder) {
    $files = @(Get-ChildItem -LiteralPath $Folder -Force)
    $module = @($files | Where-Object Name -CMatch '^[a-f0-9]{32}\.dll$')
    $units = @($files | Where-Object Name -CEQ 'library-jit.cache')
    if ($module.Count -ne 1 -or $units.Count -ne 1) { throw 'Expected exactly one module and one unit cache.' }
    foreach ($file in ($module + $units)) {
        if ($file.PSIsContainer -or $file.LinkType -or !$file.Length) { throw 'Invalid module or unit cache.' }
        $file
    }
}
function Get-Snapshot([string]$Folder) {
    (Get-ChildItem -LiteralPath $Folder -Force | Sort-Object Name | ForEach-Object {
        if ($_.PSIsContainer -or $_.LinkType) { throw 'Unexpected subdirectory or link.' }
        '{0}={1}:{2}' -f $_.Name, $_.Length, (Get-FileHash -LiteralPath $_.FullName).Hash
    }) -join ','
}
if (Test-Path -LiteralPath $cache) {
    if (Get-ChildItem -Force -LiteralPath $cache) { throw 'Must use a fresh install.' }
} else { New-Item -ItemType Directory -Path $cache | Out-Null }
if ($consumer) {
    if ($env:RUNNER_ARCH -eq 'ARM64') {
        # Native setup supplies the verified game data. Run only the x64 test host in emulation.
        foreach ($dll in $runtime) {
            Copy-Item -LiteralPath (Join-Path $Bundle $dll) -Destination $Install -Force
        }
    }
    foreach ($item in (Get-ModuleFiles $Bundle)) { Copy-Item -LiteralPath $item.FullName -Destination $cache }
    $before = Get-Snapshot $cache
    $env:TL_X64_CACHE_ONLY = '1'
} else { $env:TL_X64_CACHE_ONLY = '0'; $env:SHUTTLE_BUILD_AOT = '1' }
Copy-Item -LiteralPath (Join-Path $Bundle $hostName) -Destination $Install -Force
$hostDigest = (Get-FileHash -LiteralPath (Join-Path $Install $hostName)).Hash.ToLowerInvariant()
$env:TL_X64_OPT = '0'
$env:TL_X64_JOBS = '5'
$env:TL_PVZ2_CDN = 'offline'
$env:WEBVIEW2_USER_DATA_FOLDER = Join-Path $Install 'webview-test'
$stdout = Join-Path $Install "test-$Mode.stdout"
$stderr = Join-Path $Install "test-$Mode.stderr"
$timer = [Diagnostics.Stopwatch]::StartNew()
$limit = if ($consumer) { 240 } else { 1800 }
$frame = $null
$proc = Start-Process -FilePath (Join-Path $Install $hostName) -WorkingDirectory $Install -WindowStyle Hidden -ArgumentList 'shuttle.apk game-data libEGL.dll libGLESv2.dll' -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
try {
    while ($true) {
        Start-Sleep -Seconds 2
        $proc.Refresh()
        $log = [string](Get-Content -LiteralPath $stderr -Raw) + [string](Get-Content -LiteralPath $stdout -Raw)
        if ($proc.HasExited) { throw "Host exited $($proc.ExitCode) before completing observation." }
        if ($log -match 'AOT-00[123]|MEM-002|undefined instruction|cache-only mode: required|display startup failed|shuttle: startup failed|CDN live |CDN cache updated|(?m)^[ \t]*\r?\n[ \t]*\r?\n') {
            throw "Rejected startup marker '$($Matches[0])'."
        }
        if ($null -eq $frame) {
            if ($log -match 'egl: swap #3,') {
                $frame = $timer.Elapsed.TotalSeconds
                $source = if ($consumer) { 'cached' } else { 'compiled' }
                $path = if ($consumer) { 'cache-only' } else { 'build' }
                $checks = @('shuttle: first frame presented', 'AOT host stubs=65535/65535 jump helpers=2/2',
                    "AOT post-init mode=$path status=ok changed_slots=[1-9][0-9]* lookups=[1-9][0-9]* first_failure=0",
                    'AOT callback returns=236\b', 'AOT offline callbacks=236/236 profile_entries=256/256\b',
                    'libczProject\.so\s+initialised \(255 constructors\)', 'libczProject\.so JNI_OnLoad -> 65542',
                    "module ready, [1-9][0-9]+ functions \($source\)")
                if ($consumer) { $checks += 'cache-only mode enabled' }
                foreach ($pattern in $checks) { if ($log -notmatch $pattern) { throw "Missing marker $pattern" } }
                $log -split '\r?\n' | Where-Object { $_ -match 'x64: AOT (post-init|callback returns|offline callbacks)' }
                "mode=$Mode third_frame_observed_s=$frame"
            } elseif ($timer.Elapsed.TotalSeconds -gt $limit) { throw 'Timed out before third frame.' }
        }
        if ($null -ne $frame -and $timer.Elapsed.TotalSeconds - $frame -ge $WatchSeconds) { break }
    }
    if ($log -notmatch 'AGE_GATE_SHOWN|NOTICE_SHOWN') { throw 'No first-run form event.' }
    if ($log -notmatch 'CDN fallback \(forced offline\)') { throw 'No forced-offline CDN check.' }
    $diagnosticChecks = @(
        'SHUTTLE diagnostics-2 Windows session started',
        "environment=host_sha256:$hostDigest\b",
        'fixed-size x64 surface, skipping guest resize scan',
        'environment=architecture:x64',
        'environment=cpu_features sse2=',
        'stage=02-environment status=ok',
        'stage=03-inputs status=ready',
        'stage=07-memory-runtime status=ok',
        'stage=08-translation-runtime status=ok',
        'stage=14-first-frame status=ok',
        'telemetry=runtime'
    )
    foreach ($pattern in $diagnosticChecks) {
        if ($log -notmatch $pattern) { throw "Missing startup diagnostic field '$pattern'." }
    }
    if ($log -match "the guest's app object was not found") { throw 'Unexpected resize scan.' }
    "host_sha256=$hostDigest"
    $log -split '\r?\n' | Where-Object {
        $_ -match '^(?:stage=(?:02-environment|03-inputs|07-memory-runtime|08-translation-runtime|14-first-frame|15-window-ready) |AOT descriptor coverage=)' -or
        $_ -match 'x64: (?:module ready|AOT host stubs|cache-only mode enabled)|libczProject\.so JNI_OnLoad ->|shuttle: first frame presented|egl: swap #3,|Event: AGE_GATE_SHOWN'
    }
    "mode=$Mode peak_working_set_bytes=$($proc.PeakWorkingSet64) observation_s=$WatchSeconds form=shown"
} finally {
    if (!$proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
}
if ($consumer) {
    if ($before -cne (Get-Snapshot $cache)) { throw 'Cache changed during load.' }
    'Transferred game module and unit cache loaded read-only.'
} else {
    foreach ($item in (Get-ModuleFiles $cache)) { Copy-Item -LiteralPath $item.FullName -Destination $Bundle }
    foreach ($dll in $runtime) {
        Copy-Item -LiteralPath (Join-Path $Install $dll) -Destination $Bundle
    }
    if (@(Get-ChildItem -LiteralPath $Bundle -Force).Count -ne (3 + $runtime.Count)) { throw 'Unexpected files in test artifact.' }
}
