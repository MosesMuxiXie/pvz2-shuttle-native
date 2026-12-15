param([Parameter(Mandatory)][string]$Install)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or (Test-Path -LiteralPath $Install)) { throw 'Expected an unused CI directory.' }
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name
"runner=$env:RUNNER_ARCH cpu=$cpu"
$setup = Join-Path $env:RUNNER_TEMP 'r9-input.exe'
$base = 'https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9'
if ($env:RUNNER_ARCH -eq 'ARM64') {
    $arch = 'arm64'
    $length = 2098274874
    $digest = '262d8f89080f4cb7140b99a98d01743afb430454d11fde4b43e44e3f5fc7f41d'
} else {
    $arch = 'x64'
    $length = 2134754441
    $digest = '9f93b6e46af567f05f51f74e8369651cdde0bb9a77dcb4b263e0c2fc85d1cb8f'
}
Invoke-WebRequest -Uri "$base/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-$arch.exe" -OutFile $setup -MaximumRetryCount 3
if ((Get-Item -LiteralPath $setup).Length -ne $length -or (Get-FileHash -LiteralPath $setup).Hash -ne $digest) {
    throw 'r9 download or integrity check failed.'
}
$arguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /DIR="' + $Install + '"'
$setupResult = Start-Process -FilePath $setup -ArgumentList $arguments -Wait -PassThru -WindowStyle Hidden
if ($setupResult.ExitCode) { throw "r9 setup exited with $($setupResult.ExitCode)." }
$expected = @{
    'shuttle.apk' = '003f08210bbe737ffa5315dda2d5b8aed836aa59ebd52ada0dfa5c9dcedc716a'
    'game-data/sdcard/Android/obb/com.ea.game.pvz2_shu/main.460.com.ea.game.pvz2_shu.obb' = '93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be'
}
foreach ($file in $expected.Keys) {
    if ((Get-FileHash -LiteralPath (Join-Path $Install $file)).Hash -ne $expected[$file]) { throw "SHA-256 mismatch for $file" }
}
