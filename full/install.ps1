# PvZ2SHUTTLE 一键安装（随全量包分发，放在 zip 根）
#
# 用法（在解压出来的目录里）：
#   pwsh -File install.ps1 -Target D:\PvZ2SHUTTLE
#   pwsh -File install.ps1 -Target D:\PvZ2SHUTTLE -DryRun      # 只打印计划
#   pwsh -File install.ps1 -Target D:\PvZ2SHUTTLE -NoPayload   # 只装程序，不搬 OBB/obb_packages
#   pwsh -File install.ps1 -Target D:\PvZ2SHUTTLE -FromZip .\PvZ2SHUTTLE-0.1.0-win64-full.zip
#
# 它做什么：
#   1) 把程序树（PvZ2SHUTTLE.exe / content / generated / assets / LICENSES.md）复制到目标目录，
#      内容相同的文件跳过（按长度 + mtime 判断），所以重复运行只补差异；
#   2) 把 payload/ 摆到位：obb_packages -> <Target>\data\obb_packages，
#      *.obb -> <Target>\data\obb，*.rsbpatch -> <Target>\data\patches（同卷内用改名，不复制 2 GB）；
#   3) 写 <Target>\env.ps1，导出 PVZ_ASSET_ROOT / PVZ2_OBB_DIR（只有 Python 工具链需要；游戏本体不需要环境变量）；
#   4) 打印下一步命令。
#
# 幂等：从不已删除目标目录里的东西，已有存档（saves/、progress*.json）不会被碰。

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Target,
    [string]$FromZip = "",
    [switch]$NoPayload,
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"

function Write-Step([string]$name) {
    Write-Host ""
    Write-Host "=== $name" -ForegroundColor Cyan
}

# 目标路径统一成绝对路径（相对路径按调用者的当前目录解析）
$target = [IO.Path]::GetFullPath($Target)
if ($target.Length -gt 3) { $target = $target.TrimEnd('\', '/') }

$stats = [ordered]@{
    copied     = 0
    unchanged  = 0
    moved      = 0
    bytesCopy  = [long]0
    payloadArx = 0
}

function Copy-Tree {
    param([string]$Source, [string]$Destination, [string[]]$Exclude = @())
    $result = [pscustomobject]@{ copied = 0; unchanged = 0; bytes = [long]0 }
    $files = Get-ChildItem -LiteralPath $Source -Recurse -File -Force
    foreach ($file in $files) {
        $relative = $file.FullName.Substring($Source.Length).TrimStart('\', '/')
        $skip = $false
        foreach ($pattern in $Exclude) {
            if ($relative -like $pattern) { $skip = $true; break }
        }
        if ($skip) { continue }
        $destPath = Join-Path $Destination $relative
        $parent = Split-Path -Parent $destPath
        if (-not $DryRun -and -not (Test-Path -LiteralPath $parent)) {
            New-Item -ItemType Directory -Force -Path $parent | Out-Null
        }
        $existing = Get-Item -LiteralPath $destPath -ErrorAction SilentlyContinue
        if ($existing -and $existing.Length -eq $file.Length -and
            $existing.LastWriteTimeUtc -eq $file.LastWriteTimeUtc) {
            $result.unchanged++
            $stats.unchanged++
            continue
        }
        if (-not $DryRun) {
            Copy-Item -LiteralPath $file.FullName -Destination $destPath -Force
        }
        $result.copied++
        $result.bytes += $file.Length
        $stats.copied++
        $stats.bytesCopy += $file.Length
    }
    return $result
}

# 同卷时用 Move（OBB 是 2 GB，复制一次就要多占 2 GB I/O）；跨卷退回“复制后删源”。
function Move-ItemQuiet {
    param([string]$Source, [string]$Destination)
    if ($DryRun) { $stats.moved++; return }
    $parent = Split-Path -Parent $Destination
    if (-not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    try {
        Move-Item -LiteralPath $Source -Destination $Destination -Force
    } catch {
        Copy-Item -LiteralPath $Source -Destination $Destination -Force
        Remove-Item -LiteralPath $Source -Force
    }
    $stats.moved++
}

$zip = ""
if ($FromZip -ne "") {
    $candidate = [IO.Path]::GetFullPath($FromZip)
    if (-not (Test-Path -LiteralPath $candidate)) { throw "找不到压缩包：$candidate" }
    $zip = $candidate
}

Write-Host "PvZ2SHUTTLE 安装"
Write-Host "  目标：$target"
if ($zip) { Write-Host "  来源：$zip（先解压再摆放）" }
if ($DryRun) { Write-Host "  [DryRun] 只打印计划，不落盘" -ForegroundColor Yellow }

# ---- 1) 拿到程序树 -----------------------------------------------------------
if ($zip) {
    Write-Step "解压 $([IO.Path]::GetFileName($zip))"
    if (-not $DryRun) {
        New-Item -ItemType Directory -Force -Path $target | Out-Null
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($zip, $target, $true)
    }
    $source = $target
    Write-Host "  解压到 $target"
} else {
    $source = $PSScriptRoot
    if (-not (Test-Path -LiteralPath (Join-Path $source "PvZ2SHUTTLE.exe"))) {
        throw "这个目录里没有 PvZ2SHUTTLE.exe：$source（要么在解压出来的包目录里运行，要么用 -FromZip）"
    }
    if ([IO.Path]::GetFullPath($source) -ne $target) {
        Write-Step "复制程序树"
        $tree = Copy-Tree -Source $source -Destination $target -Exclude @("payload\*", "payload/*")
        Write-Host ("  复制 {0} 个文件（{1:N1} MB），跳过未变 {2} 个" -f $tree.copied, ($tree.bytes / 1MB), $tree.unchanged)
    } else {
        Write-Host "  已经在目标目录里，跳过复制"
    }
}

# ---- 2) payload 摆放 ---------------------------------------------------------
$payload = Join-Path $source "payload"
if ($NoPayload) {
    Write-Step "payload"
    Write-Host "  （-NoPayload：跳过 OBB / 补丁 / obb_packages）"
} elseif (-not (Test-Path -LiteralPath $payload)) {
    Write-Step "payload"
    Write-Host "  （包里没有 payload/，只装程序）"
} else {
    Write-Step "摆放 payload（OBB / 补丁 / obb_packages）"
    $data = Join-Path $target "data"
    $packages = Join-Path $payload "obb_packages"
    if (Test-Path -LiteralPath $packages) {
        $destPackages = Join-Path $data "obb_packages"
        $pk = Copy-Tree -Source $packages -Destination $destPackages
        Write-Host ("  obb_packages -> data\obb_packages（复制 {0}，未变 {1}）" -f $pk.copied, $pk.unchanged)
        if (-not $DryRun) {
            # 摆完就删掉 payload 里的副本，否则磁盘上会同时存在两份（约 45 MB，但 OBB 是 GB 级）
            Remove-Item -LiteralPath $packages -Recurse -Force
        }
    }
    foreach ($obb in Get-ChildItem -LiteralPath $payload -Filter *.obb -File -ErrorAction SilentlyContinue) {
        Move-ItemQuiet -Source $obb.FullName -Destination (Join-Path $data ("obb\" + $obb.Name))
        $stats.payloadArx++
        Write-Host "  $($obb.Name) -> data\obb\"
    }
    foreach ($patch in Get-ChildItem -LiteralPath $payload -Filter *.rsbpatch -File -ErrorAction SilentlyContinue) {
        Move-ItemQuiet -Source $patch.FullName -Destination (Join-Path $data ("patches\" + $patch.Name))
        $stats.payloadArx++
        Write-Host "  $($patch.Name) -> data\patches\"
    }
    if (-not $DryRun) {
        $rest = Get-ChildItem -LiteralPath $payload -Recurse -File -ErrorAction SilentlyContinue
        if (-not $rest -or ($rest | Measure-Object).Count -eq 0) {
            Remove-Item -LiteralPath $payload -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

# ---- 3) env.ps1 --------------------------------------------------------------
$envFile = Join-Path $target "env.ps1"
$envBody = @(
    "# 由 install.ps1 生成；只有 Python 工具链（tools/contentc、tools/snapshot_baseline.py 等）需要它。",
    "# 游戏本体不需要任何环境变量：assets/ 就在 exe 旁边。",
    "# 用法： . .\env.ps1",
    ("`$env:PVZ_ASSET_ROOT = '{0}'" -f ((Join-Path $target "assets") -replace "'", "''")),
    ("`$env:PVZ2_OBB_DIR   = '{0}'" -f ((Join-Path $target "data\obb_packages") -replace "'", "''"))
) -join "`n"
if (-not $DryRun) {
    [IO.File]::WriteAllText($envFile, $envBody + "`n", (New-Object Text.UTF8Encoding $false))
}

# ---- 4) 汇报 ----------------------------------------------------------------
$exe = Join-Path $target "PvZ2SHUTTLE.exe"
Write-Step "完成"
Write-Host ("  复制 {0} 个文件 / {1:N1} MB；未变 {2} 个；搬运 payload {3} 项" -f `
    $stats.copied, ($stats.bytesCopy / 1MB), $stats.unchanged, $stats.payloadArx)
Write-Host "  env.ps1：$envFile"
$saves = @()
if (Test-Path -LiteralPath (Join-Path $target "saves")) { $saves += "saves\" }
$saves += (Get-ChildItem -LiteralPath $target -Filter "progress*.json" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
if ($saves.Count -gt 0) { Write-Host ("  保留已有存档：{0}" -f ($saves -join "、")) }

Write-Host ""
Write-Host "下一步（不需要设任何环境变量）：" -ForegroundColor Green
Write-Host "  cd `"$target`""
Write-Host "  .\PvZ2SHUTTLE.exe --menu content"
Write-Host "  .\PvZ2SHUTTLE.exe --run-level content beach_23 --seconds 30"
Write-Host ""
Write-Host "只有跑 Python 工具链时才需要：  . .\env.ps1"
