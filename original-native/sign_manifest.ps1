param(
    [Parameter(Mandatory = $true)][string]$InputManifest,
    [Parameter(Mandatory = $true)][string]$OutputManifest,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$inputPath = (Resolve-Path -LiteralPath $InputManifest).Path
$outputPath = [IO.Path]::GetFullPath($OutputManifest)
if ($inputPath -eq $outputPath) { throw 'Input and output manifests must be different files.' }
if ((Test-Path -LiteralPath $outputPath) -and -not $Force) {
    throw 'Output already exists. Pass -Force only when replacing this signed manifest is intended.'
}

$keyPath = Join-Path $env:LOCALAPPDATA 'PvZ2SHUTTLE\release-signing\r10-ed25519.dpapi'
if (-not (Test-Path -LiteralPath $keyPath -PathType Leaf)) {
    throw 'The user-protected r10 signing key is not available on this Windows account.'
}
$toolPath = Join-Path $PSScriptRoot 'ed25519_tool.cjs'
$node = (Get-Command node.exe -ErrorAction Stop).Source
$entropy = [Text.Encoding]::UTF8.GetBytes('PvZ2SHUTTLE|r10|Ed25519|release-key|2026-12')
$privateDer = [Security.Cryptography.ProtectedData]::Unprotect(
    [IO.File]::ReadAllBytes($keyPath), $entropy,
    [Security.Cryptography.DataProtectionScope]::CurrentUser)
$manifestBytes = [IO.File]::ReadAllBytes($inputPath)
$packet = [byte[]]::new(4 + $privateDer.Length + $manifestBytes.Length)
$keyLength = [BitConverter]::GetBytes([uint32]$privateDer.Length)
if ([BitConverter]::IsLittleEndian) { [Array]::Reverse($keyLength) }
[Buffer]::BlockCopy($keyLength, 0, $packet, 0, 4)
[Buffer]::BlockCopy($privateDer, 0, $packet, 4, $privateDer.Length)
[Buffer]::BlockCopy($manifestBytes, 0, $packet, 4 + $privateDer.Length, $manifestBytes.Length)

$temporary = "$outputPath.$([guid]::NewGuid().ToString('N')).tmp"
$process = [Diagnostics.Process]::new()
$process.StartInfo = [Diagnostics.ProcessStartInfo]::new()
$process.StartInfo.FileName = $node
$process.StartInfo.UseShellExecute = $false
$process.StartInfo.RedirectStandardInput = $true
$process.StartInfo.RedirectStandardOutput = $true
$process.StartInfo.RedirectStandardError = $true
[void]$process.StartInfo.ArgumentList.Add($toolPath)
[void]$process.StartInfo.ArgumentList.Add('--sign-stdin')
try {
    if (-not $process.Start()) { throw 'Could not start the local Ed25519 signer.' }
    $process.StandardInput.BaseStream.Write($packet, 0, $packet.Length)
    $process.StandardInput.Close()
    $signedJson = $process.StandardOutput.ReadToEnd()
    $errorText = $process.StandardError.ReadToEnd()
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) { throw 'The Ed25519 signer rejected the manifest.' }
    $signed = $signedJson | ConvertFrom-Json
    if ($signed.signature.key_id -ne 'r10-ed25519-20261215') {
        throw 'The signer returned an unexpected key identity.'
    }
    $parent = Split-Path -Parent $outputPath
    [void][IO.Directory]::CreateDirectory($parent)
    [IO.File]::WriteAllText($temporary, $signedJson, [Text.UTF8Encoding]::new($false))
    if (Test-Path -LiteralPath $outputPath) {
        if (-not $Force) { throw 'Output appeared during signing. Refusing to replace it.' }
        [IO.File]::Move($temporary, $outputPath, $true)
    } else {
        [IO.File]::Move($temporary, $outputPath)
    }
    Write-Output $outputPath
} finally {
    if ($process -and -not $process.HasExited) { $process.Kill($true) }
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
    [Array]::Clear($privateDer, 0, $privateDer.Length)
    [Array]::Clear($packet, 0, $packet.Length)
    [Array]::Clear($manifestBytes, 0, $manifestBytes.Length)
    $signedJson = $null
    $errorText = $null
}
