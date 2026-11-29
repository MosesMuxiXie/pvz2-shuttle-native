# S7 打包：干净构建 -> install 树 -> LICENSES.md -> zip -> sha256 -> 无源码树冒烟
#
# 用法（在仓库根目录）：
#   pwsh -File tools/package.ps1              # 薄包：构建 + 打包 + 解压冒烟（21.8 MB 量级）
#   pwsh -File tools/package.ps1 -SkipBuild    # 复用 build/package 的产物，只重打包
#   pwsh -File tools/package.ps1 -IncludeAssets  # 额外把 assets/ 软链到暂存树（不进 zip）
#
#   pwsh -File tools/package.ps1 -Full                       # 全量自包含包（约 9 GB，30-60 分钟）
#   pwsh -File tools/package.ps1 -Full -AssetRoot <dir>      # 用替换的素材树（缩样验证逻辑）
#   pwsh -File tools/package.ps1 -Full -SkipBuild -CompressionLevel Fastest
#
# 产物：
#   薄包：dist/PvZ2SHUTTLE-<ver>/            暂存树（= zip 的内容）
#         dist/PvZ2SHUTTLE-<ver>-win64.zip   发布包
#         dist/PvZ2SHUTTLE-<ver>-sha256.txt  校验文件
#   全量：work/package-full/stage/          暂存树（-KeepStage 保留，否则打完即删）
#         dist/PvZ2SHUTTLE-<ver>-win64-full.zip
#         dist/PvZ2SHUTTLE-<ver>-win64-full-sha256.txt
#
# 为什么薄包的 assets 不进 zip：assets 是 4.7 GB 的模组素材（从用户自己的 OBB/资源包提取），
# 薄包假设用户本机已经有一份素材树。`-Full` 就是为了「下载回来就能跑」：把 assets 全量、
# OBB/补丁/obb_packages 一起打进 zip，并用 install.ps1 一条命令摆好（见 docs/reviews/2026-11-27-installer.md）。

[CmdletBinding()]
param(
    [string]$Configuration = "Release",
    [string]$OutDir = "dist",
    [switch]$SkipBuild,
    [switch]$IncludeAssets,
    [switch]$Full,
    [string]$AssetRoot = "",
    [string]$CompressionLevel = "",
    [switch]$SkipSelfCheck,
    [switch]$KeepStage,
    [switch]$KeepExtract,
    [switch]$VerifyPayload
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot          # 仓库根
Set-Location $root

# cmake 常常不在 PATH 上（本机就是），按 build_native.ps1 的同一条搜索链找它：
# PATH -> vswhere 的 VS 安装目录 -> 明确报错。代理变量要清掉，否则 FetchContent 走代理。
foreach ($name in 'HTTP_PROXY', 'HTTPS_PROXY', 'NO_PROXY', 'ALL_PROXY', 'FTP_PROXY') {
    [System.Environment]::SetEnvironmentVariable($name, $null)
}
$env:MSBUILDDISABLENODEREUSE = '1'
$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $install = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($install) { $cmake = Join-Path $install 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' }
    }
}
if (-not $cmake -or -not (Test-Path -LiteralPath $cmake)) {
    throw 'CMake not found. Install CMake and Visual Studio 2022 C++ Build Tools.'
}
Write-Host "cmake=$cmake"

function Step([string]$name, [scriptblock]$body) {
    Write-Host ""
    Write-Host "=== $name" -ForegroundColor Cyan
    & $body
    if ($LASTEXITCODE -ne 0 -and $null -ne $LASTEXITCODE) {
        throw "$name 失败（exit $LASTEXITCODE）"
    }
}

function Format-Bytes([long]$n) {
    if ($n -ge 1GB) { return ("{0:N2} GB" -f ($n / 1GB)) }
    if ($n -ge 1MB) { return ("{0:N1} MB" -f ($n / 1MB)) }
    return ("{0:N0} B" -f $n)
}

# 版本号的唯一来源就是 CMakeLists 里的 project(... VERSION x)
$cmakeText = Get-Content (Join-Path $root "native/CMakeLists.txt") -Raw
$m = [regex]::Match($cmakeText, 'project\(PvZ2SHUTTLE\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)')
if (-not $m.Success) { throw "native/CMakeLists.txt 里找不到 project(... VERSION)" }
$version = $m.Groups[1].Value
$dataVersion = [regex]::Match($cmakeText, 'set\(PVZ_DATA_VERSION\s+"([^"]+)"')
$dataVersion = if ($dataVersion.Success) { $dataVersion.Groups[1].Value } else { "unknown" }
Write-Host "version=$version data=$dataVersion full=$Full"

$buildDir = Join-Path $root "build/package"
if ($Full) {
    $stage = Join-Path $root "work/package-full/stage"
    $zip = Join-Path $root "$OutDir/PvZ2SHUTTLE-$version-win64-full.zip"
    $sumFile = Join-Path $root "$OutDir/PvZ2SHUTTLE-$version-win64-full-sha256.txt"
} else {
    $stage = Join-Path $root "$OutDir/PvZ2SHUTTLE-$version"
    $zip = Join-Path $root "$OutDir/PvZ2SHUTTLE-$version-win64.zip"
    $sumFile = Join-Path $root "$OutDir/PvZ2SHUTTLE-$version-sha256.txt"
}
if ($CompressionLevel -eq "") { $CompressionLevel = if ($Full) { "Fastest" } else { "Optimal" } }

# The artwork tree is not in the repository and `PVZ_ASSET_SOURCE` is a CACHE variable, so a build
# directory created before that tree was seen keeps the stale value (that is how the first package
# run ended up with no `assets/ui` and failed the `--menu` smoke on a missing Chinese font).
# `$root` is repo/pvz2-shuttle-pc, so the workspace root is two levels up.
$workspace = Split-Path -Parent (Split-Path -Parent $root)
if ($AssetRoot -ne "") {
    $assetSource = [IO.Path]::GetFullPath($AssetRoot)
} else {
    $assetSource = Join-Path $workspace "PvZ2SHUTTLE/assets"
}
if (-not (Test-Path -LiteralPath (Join-Path $assetSource "ui/font_zh.ttc"))) {
    throw "找不到素材树 $assetSource（至少要有 ui/font_zh.ttc，否则包里的 --menu 跑不起来）"
}
Write-Host "assets=$assetSource"
Step "配置（$Configuration, desktop, 不建测试）" {
    & $cmake -S native -B $buildDir -G "Visual Studio 17 2022" -A x64 `
        "-DPVZ_ENABLE_DESKTOP=ON" "-DBUILD_TESTING=OFF" "-DPVZ_DATA_VERSION=$dataVersion" `
        "-DPVZ_ASSET_SOURCE=$assetSource"
}

if (-not $SkipBuild) {
    Step "构建" { & $cmake --build $buildDir --config $Configuration --clean-first }
} else {
    Write-Host "（-SkipBuild：复用 $buildDir）" -ForegroundColor Yellow
}

Step "安装到暂存树" {
    if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
    & $cmake --install $buildDir --config $Configuration --prefix $stage
    # freetype 的 CMakeLists 无条件安装开发文件（ft2build.h / freetype.lib / *.cmake / pkgconfig），
    # 混进发行树只会让人以为这是个 SDK。安装完按名删掉，不跟上游 CMake 的选项较劲。
    foreach ($devDir in @("include", "lib")) {
        $path = Join-Path $stage $devDir
        if (Test-Path -LiteralPath $path) {
            Remove-Item -LiteralPath $path -Recurse -Force
            Write-Host "  去掉开发文件 $devDir/"
        }
    }
}

Step "生成 LICENSES.md（从 NOTICE.md）" {
    $notice = Join-Path $root "NOTICE.md"
    if (-not (Test-Path $notice)) { throw "缺 NOTICE.md，拒绝出包" }
    $header = @(
        "# LICENSES — 本发行包的第三方组件与权利声明",
        "",
        "本文件由 ``tools/package.ps1`` 从仓库根的 ``NOTICE.md`` 逐字生成，不要手工编辑。",
        "重新生成：``pwsh -File tools/package.ps1``。",
        "",
        "构建：PvZ2SHUTTLE $version（数据包 $dataVersion）。",
        "源代码许可：MIT（见仓库 LICENSE）。随包素材的版权与再分发条件见下。",
        ""
    ) -join "`n"
    $bodyText = (Get-Content $notice -Raw) -replace "`r`n", "`n"
    # 只保留一张表头（NOTICE 的首行标题换成 LICENSES 的）
    $bodyText = $bodyText -replace '^# NOTICE — [^\n]*\n', ''
    $text = $header + $bodyText
    [IO.File]::WriteAllText((Join-Path $stage "LICENSES.md"), $text, (New-Object Text.UTF8Encoding $false))
    Write-Host ("LICENSES.md {0} B" -f (Get-Item (Join-Path $stage "LICENSES.md")).Length)
}

if ($IncludeAssets -and -not $Full) {
    Step "挂 assets（不进 zip，仅暂存树）" {
        $link = Join-Path $stage "assets"
        if (-not (Test-Path $link)) {
            New-Item -ItemType Junction -Path $link -Target $assetSource | Out-Null
        }
        Write-Host "junction: $link -> $assetSource"
    }
}

if ($Full) {
    # ---- 全量素材：真的一份份写进暂存树（junction 不进 zip，这里必须落地）----------------
    Step "复制全量 assets（$assetSource）" {
        $destAssets = Join-Path $stage "assets"
        # CMake 的 install(DIRECTORY .../ui) 会把「源是链接」的 ui 原样装成一条绝对符号链接
        # （`\??\D:\...`）。那条链接指向我们自己的素材树，往里 Copy-Item 会报
        # `The filename, directory name, or volume label syntax is incorrect`。
        # 所以先把整个 stage\assets 清掉，但**只删链接本身、绝不跟进去删源**。
        if (Test-Path -LiteralPath $destAssets) {
            foreach ($item in (Get-ChildItem -LiteralPath $destAssets -Force)) {
                if ($item.LinkType) {
                    if ($item.PSIsContainer) { [IO.Directory]::Delete($item.FullName, $false) }
                    else { [IO.File]::Delete($item.FullName) }
                } else {
                    Remove-Item -LiteralPath $item.FullName -Recurse -Force
                }
            }
        }
        New-Item -ItemType Directory -Force -Path $destAssets | Out-Null
        # 素材树里 `db/plants`、`db/projectiles`、`db/zombies` 是 junction，`-FollowSymlink` 让枚举
        # 真的走进去；逐个文件复制而不是 Copy-Item -Recurse，这样「到底拷了多少」是可数的。
        foreach ($dir in (Get-ChildItem -LiteralPath $assetSource -Recurse -Directory -Force -FollowSymlink)) {
            $relative = $dir.FullName.Substring($assetSource.Length).TrimStart('\', '/')
            New-Item -ItemType Directory -Force -Path (Join-Path $destAssets $relative) | Out-Null
        }
        $files = Get-ChildItem -LiteralPath $assetSource -Recurse -File -Force -FollowSymlink
        $copied = 0
        $bytes = [long]0
        foreach ($file in $files) {
            $relative = $file.FullName.Substring($assetSource.Length).TrimStart('\', '/')
            Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $destAssets $relative) -Force
            $copied++
            $bytes += $file.Length
        }
        Write-Host ("  assets {0} 个文件 / {1}" -f $copied, (Format-Bytes $bytes))
        $check = (Get-ChildItem -LiteralPath $destAssets -Recurse -File | Measure-Object Length -Sum)
        if ($check.Count -ne $copied) { throw "assets 复制后文件数 $($check.Count) != $copied" }
    }

    # ---- payload：OBB / 补丁 / obb_packages（「重新生成内容」用；运行时不读）-------------
    $mainObb = Join-Path $workspace "main.460.com.ea.game.pvz2_shu.obb"
    $obb4601 = Join-Path $workspace "work/versions/460.1.obb"
    $patch1 = Join-Path $workspace "work/versions/_incoming/460.1_460.2.rsbpatch"
    $patch2 = Join-Path $workspace "work/versions/_incoming/460.2_460.9.rsbpatch"
    $packages = Join-Path $workspace "work/obb_packages"
    Step "复制 payload（OBB / 补丁 / obb_packages）" {
        $payload = Join-Path $stage "payload"
        New-Item -ItemType Directory -Force -Path $payload | Out-Null
        # 期望值来自 docs/reviews/2026-11-25-rsbpatch.md 与 tools/contentc 的输入；对不上就停，
        # 别把半截 OBB 打进 9 GB 的包里。
        $expect = @(
            @{ path = $mainObb; bytes = 2096463872; label = "main OBB (460.9)" },
            @{ path = $obb4601; bytes = 2095579136; label = "460.1 OBB" },
            @{ path = $patch1; bytes = 2686247; label = "460.1 -> 460.2 rsbpatch" },
            @{ path = $patch2; bytes = 9767076; label = "460.2 -> 460.9 rsbpatch" }
        )
        foreach ($e in $expect) {
            if (-not (Test-Path -LiteralPath $e.path)) { throw "缺 $($e.label)：$($e.path)" }
            $len = (Get-Item -LiteralPath $e.path).Length
            if ($len -ne $e.bytes) { throw "$($e.label) 尺寸不对：$len != $($e.bytes)（$($e.path)）" }
        }
        if (-not (Test-Path -LiteralPath $packages)) { throw "缺 obb_packages：$packages" }
        $pkgCount = (Get-ChildItem -LiteralPath $packages -Recurse -File).Count
        if ($pkgCount -lt 2000) { throw "obb_packages 只有 $pkgCount 个文件（期望 2100+）" }

        foreach ($e in $expect) {
            $name = Split-Path -Leaf $e.path
            $sw = [Diagnostics.Stopwatch]::StartNew()
            Copy-Item -LiteralPath $e.path -Destination (Join-Path $payload $name) -Force
            $sw.Stop()
            Write-Host ("  {0}  {1}  {2:N1} s" -f $name, (Format-Bytes $e.bytes), $sw.Elapsed.TotalSeconds)
            if ($VerifyPayload) {
                $src = (Get-FileHash -LiteralPath $e.path -Algorithm SHA256).Hash.ToLower()
                $dst = (Get-FileHash -LiteralPath (Join-Path $payload $name) -Algorithm SHA256).Hash.ToLower()
                if ($src -ne $dst) { throw "$name 复制后 sha256 不一致：$src != $dst" }
                Write-Host "    sha256 $src"
            }
        }
        $destPackages = Join-Path $payload "obb_packages"
        $sw = [Diagnostics.Stopwatch]::StartNew()
        Copy-Item -LiteralPath $packages -Destination $destPackages -Recurse -Force
        $sw.Stop()
        $pkgBytes = (Get-ChildItem -LiteralPath $destPackages -Recurse -File | Measure-Object Length -Sum).Sum
        Write-Host ("  obb_packages  {0} 个文件 / {1}  {2:N1} s" -f $pkgCount, (Format-Bytes $pkgBytes), $sw.Elapsed.TotalSeconds)
        $gaps = (Get-ChildItem -LiteralPath $destPackages -Recurse -File).Count
        if ($gaps -ne $pkgCount) { throw "obb_packages 复制后文件数 $gaps != $pkgCount" }
    }

    Step "放入 install.ps1" {
        $installer = Join-Path $root "tools/install.ps1"
        if (-not (Test-Path -LiteralPath $installer)) { throw "缺 tools/install.ps1" }
        Copy-Item -LiteralPath $installer -Destination (Join-Path $stage "install.ps1") -Force
        Write-Host ("  install.ps1 {0:N0} B" -f (Get-Item (Join-Path $stage "install.ps1")).Length)
    }
}

Step "打 zip（$CompressionLevel）" {
    New-Item -ItemType Directory -Force -Path (Join-Path $root $OutDir) | Out-Null
    if (Test-Path $zip) { Remove-Item $zip -Force }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    if ($Full) {
        # Compress-Archive 在 GB 级内容上会先把条目重排一遍，慢且吃内存；ZipFile 直接流式写，
        # 并且自带 Zip64（这个包 9 GB 多，没有 Zip64 写不下去）。
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $level = [IO.Compression.CompressionLevel]::$CompressionLevel
        [IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, $level, $false)
    } else {
        # 只压暂存树里的真实文件（junction 会被 Compress-Archive 跟进去，所以 assets 用
        # -IncludeAssets 时改为排除）
        $items = Get-ChildItem $stage -Force | Where-Object {
            -not ($_.LinkType -eq "Junction")
        }
        Compress-Archive -Path $items.FullName -DestinationPath $zip -CompressionLevel $CompressionLevel
    }
    $sw.Stop()
    $h = Get-FileHash $zip -Algorithm SHA256
    $line = "$($h.Hash.ToLower())  $(Split-Path -Leaf $zip)"
    [IO.File]::WriteAllText($sumFile, $line + "`n", (New-Object Text.UTF8Encoding $false))
    $zipBytes = (Get-Item $zip).Length
    $entries = 0
    if ($Full) {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $reader = [IO.Compression.ZipFile]::OpenRead($zip)
        try { $entries = $reader.Entries.Count } finally { $reader.Dispose() }
    } else {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $reader = [IO.Compression.ZipFile]::OpenRead($zip)
        try { $entries = $reader.Entries.Count } finally { $reader.Dispose() }
    }
    Write-Host ("{0}  {1}" -f $line, (Format-Bytes $zipBytes))
    Write-Host ("  zip {0} / {1} 个条目 / 压缩耗时 {2:N1} s" -f (Format-Bytes $zipBytes), $entries, $sw.Elapsed.TotalSeconds)
    Write-Host "  sha256 文件：$sumFile"
}

if ($Full) {
    # ---- 解压后自检：零环境变量，从解压目录直接跑 --------------------------------
    Step "无源码树冒烟（全量包：解压后零环境变量）" {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $tmp = Join-Path ([IO.Path]::GetTempPath()) ("pvz-full-" + [guid]::NewGuid().ToString("N").Substring(0, 8))
        New-Item -ItemType Directory -Path $tmp | Out-Null
        $saved = @{}
        foreach ($n in 'PVZ_ASSET_ROOT', 'PVZ2_OBB_DIR', 'PVZ_GENERATED_DIR', 'PVZ_DATA_VERSION') {
            $saved[$n] = [Environment]::GetEnvironmentVariable($n)
            [Environment]::SetEnvironmentVariable($n, $null)
        }
        try {
            $sw = [Diagnostics.Stopwatch]::StartNew()
            [IO.Compression.ZipFile]::ExtractToDirectory($zip, $tmp)
            $sw.Stop()
            Write-Host ("  解压到 {0}  用时 {1:N1} s" -f $tmp, $sw.Elapsed.TotalSeconds)
            $exe = Join-Path $tmp "PvZ2SHUTTLE.exe"
            $content = Join-Path $tmp "content"
            if (-not (Test-Path $exe)) { throw "包里没有 PvZ2SHUTTLE.exe" }
            if (-not (Test-Path $content)) { throw "包里没有 content/" }
            if (-not (Test-Path (Join-Path $tmp "assets/ui/font_zh.ttc"))) { throw "包里没有 assets/ui/font_zh.ttc" }
            $fontBytes = (Get-ChildItem (Join-Path $tmp "assets") -Recurse -File | Measure-Object Length -Sum)
            Write-Host ("  assets {0} 个文件 / {1}" -f $fontBytes.Count, (Format-Bytes $fontBytes.Sum))

            Push-Location $tmp
            $help = ""
            try {
                $help = (& $exe --help 2>&1 | Out-String)
                $menuShot = Join-Path $tmp "menu-full.png"
                $shopShot = Join-Path $tmp "shop-full.png"
                $checks = @(
                    @{ name = "--version"; args = @("--version"); expect = "PvZ2SHUTTLE " },
                    @{ name = "--menu --frames 2"; args = @("--menu", $content, "--frames", "2", "--snapshot", $menuShot); expect = '"choice"'; png = $menuShot },
                    @{ name = "--run-level beach_23 --seconds 30"; args = @("--run-level", $content, "beach_23", "--seconds", "30"); expect = "beach_23" },
                    @{ name = "--shop-screen --frames 2"; args = @("--shop-screen", $content, "--frames", "2", "--snapshot", $shopShot); expect = '"buyable"'; png = $shopShot }
                )
                foreach ($c in $checks) {
                    $out = & $exe @($c.args) 2>&1 | Out-String
                    $code = $LASTEXITCODE
                    if ($code -ne 0) { throw ("{0} exit={1}`n{2}" -f $c.name, $code, $out) }
                    if ($out -notmatch [regex]::Escape($c.expect)) {
                        throw ("{0} 输出里没有 '{1}'`n{2}" -f $c.name, $c.expect, $out)
                    }
                    if ($c.png) {
                        if (-not (Test-Path $c.png) -or (Get-Item $c.png).Length -lt 1000) {
                            throw ("{0} 的截图没生成或过小：{1}" -f $c.name, $c.png)
                        }
                        Write-Host ("  [ok] {0} exit=0  png {1:N0} B" -f $c.name, (Get-Item $c.png).Length)
                    } else {
                        Write-Host ("  [ok] {0} exit=0" -f $c.name)
                    }
                }
                # --news：验收里点名要跑，但 0.1.0 的 CLI 没有这个动词。这里如实报「这个构建没有」，
                # 不把它伪装成通过，也不因为它让整个包失败。
                if ($help -match '--news') {
                    $out = & $exe --news $content --frames 2 2>&1 | Out-String
                    if ($LASTEXITCODE -ne 0) { throw ("--news exit={0}`n{1}" -f $LASTEXITCODE, $out) }
                    Write-Host "  [ok] --news exit=0"
                } else {
                    Write-Host "  [gap] --news：这个构建的 CLI 没有 --news（--help 里没有该动词），跳过" -ForegroundColor Yellow
                }
                $gen = Join-Path $tmp "generated"
                $n = (Get-ChildItem $gen -Filter *.json -File).Count
                if ($n -lt 30) { throw "generated/ 只有 $n 个 json，包不完整" }
                Write-Host "  [ok] generated/ $n 个 json"
                if (Test-Path (Join-Path $tmp "payload")) {
                    $left = (Get-ChildItem (Join-Path $tmp "payload") -Recurse -File | Measure-Object Length -Sum)
                    Write-Host ("  payload/ 未安装形态：{0} 个文件 / {1}" -f $left.Count, (Format-Bytes $left.Sum))
                }
            } finally { Pop-Location }
        } finally {
            foreach ($n in $saved.Keys) { [Environment]::SetEnvironmentVariable($n, $saved[$n]) }
            if ($KeepExtract) {
                Write-Host "  保留解压树：$tmp" -ForegroundColor Yellow
            } else {
                Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
            }
        }
    }
} else {
    Step "无源码树冒烟（解压到临时目录再跑）" {
        $tmp = Join-Path ([IO.Path]::GetTempPath()) ("pvz-pkg-" + [guid]::NewGuid().ToString("N").Substring(0, 8))
        New-Item -ItemType Directory -Path $tmp | Out-Null
        try {
            Expand-Archive -Path $zip -DestinationPath $tmp -Force
            $exe = Join-Path $tmp "PvZ2SHUTTLE.exe"
            if (-not (Test-Path $exe)) { throw "包里没有 PvZ2SHUTTLE.exe" }
            $content = Join-Path $tmp "content"
            if (-not (Test-Path $content)) { throw "包里没有 content/" }

            # 四条命令覆盖四类路径：版本串、世界地图（读 world_gates.json）、一场真战斗（读 content 关卡 +
            # generated 表）、一屏 UI（读 assets/ui 的中文字体）。`--menu` 的输出是 `{"choice":...}`，
            # 不是 "menu"，第一版断言写错字面量，把一条本来通过的用例判成了失败。
            $menuShot = Join-Path $tmp "menu-smoke.png"
            $checks = @(
                @{ name = "--version"; args = @("--version"); expect = "PvZ2SHUTTLE " },
                @{ name = "--worldmap"; args = @("--worldmap", $content); expect = '"worlds"' },
                @{ name = "--run-level beach_23"; args = @("--run-level", $content, "beach_23", "--seconds", "60"); expect = "beach_23" },
                @{ name = "--menu --frames 2"; args = @("--menu", $content, "--frames", "2", "--snapshot", $menuShot); expect = '"choice"' }
            )
            foreach ($c in $checks) {
                Push-Location $tmp
                try {
                    $out = & $exe @($c.args) 2>&1 | Out-String
                    $code = $LASTEXITCODE
                } finally { Pop-Location }
                if ($code -ne 0) { throw ("{0} exit={1}`n{2}" -f $c.name, $code, $out) }
                if ($out -notmatch [regex]::Escape($c.expect)) {
                    throw ("{0} 输出里没有 '{1}'`n{2}" -f $c.name, $c.expect, $out)
                }
                Write-Host ("  [ok] {0} exit=0" -f $c.name)
            }
            if (-not (Test-Path $menuShot) -or (Get-Item $menuShot).Length -lt 1000) {
                throw "主菜单截图没生成或过小：$menuShot"
            }
            Write-Host ("  [ok] 主菜单截图 {0:N0} B" -f (Get-Item $menuShot).Length)
            # 子目录相对路径：exe 自己找不到 generated/ 或 content/ 时报错，这里当断言
            $gen = Join-Path $tmp "generated"
            $n = (Get-ChildItem $gen -Filter *.json -File).Count
            if ($n -lt 30) { throw "generated/ 只有 $n 个 json，包不完整" }
            Write-Host "  [ok] generated/ $n 个 json"
        } finally {
            Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

if ($Full -and -not $KeepStage) {
    Step "清理暂存树（-KeepStage 可保留）" {
        if (Test-Path $stage) {
            $bytes = (Get-ChildItem $stage -Recurse -File | Measure-Object Length -Sum).Sum
            Remove-Item $stage -Recurse -Force
            Write-Host ("  已删 {0}（{1}）" -f $stage, (Format-Bytes $bytes))
        }
    }
}

Write-Host ""
Write-Host "打包完成：$zip" -ForegroundColor Green
Write-Host "  体积：$(Format-Bytes (Get-Item $zip).Length)"
Write-Host "  sha256：$((Get-Content $sumFile -Raw).Trim())"
