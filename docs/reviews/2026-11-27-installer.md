# S7 全量自包含安装包（`package.ps1 -Full` + `install.ps1`）

日期：2026-11-27（本轮实测 2026-11-29）
任务：t109 —— 用户要求「环境前提全都放进安装包」，下载回来就能跑，不再手动准备素材/数据目录。

## 0. 结论

| | 薄包（现有行为，未改） | 全量包（`-Full`） |
|---|---|---|
| 产物 | `dist/PvZ2SHUTTLE-<ver>-win64.zip` | `dist/PvZ2SHUTTLE-<ver>-win64-full.zip` |
| 体积 | **21,863,756 B（20.85 MiB）**（现有文件，本轮未重打） | **6,816,458,108 B（6.35 GiB）/ 9,847 条目** |
| 内容 | exe + content + generated + `assets/ui` + 文档 | 上面全部 + **全量 `assets/`**（art audio db lawn ui world + MANIFEST_UI.json）+ `payload/`（两份 OBB、两份 rsbpatch、`obb_packages/`）+ `install.ps1` |
| 能跑 `--menu` | 需要 `PVZ_ASSET_ROOT` 或同目录 `assets/ui` | **零环境变量**（assets 就在 exe 旁边） |
| 能跑渲染/战斗美术 | 需要用户自备 4.7 GB 素材 | 开箱即有（含 4.66 GB `db/shuttle`） |
| 能重新生成 content | 需要用户自备 OBB 与 `obb_packages` | 开箱即有（`data/obb`、`data/patches`、`data/obb_packages`） |
| 压缩级别 | `Optimal`（Compress-Archive） | `Fastest`（ZipFile，Zip64） |
| 打一次的时间 | 秒级（跳过构建）／构建后在分钟级 | 缩样：压缩 261.5 s；真实：**整轮 29 分钟**（含 `--clean-first` 重建），其中压缩 398.1 s |
| 解压后自检 | 四条冒烟 | 六项（含 `--news`）+ 解压 40.5 s |
| sha256 | 见 `dist/PvZ2SHUTTLE-0.1.0-sha256.txt` | `79ef46687dd48d2230371be921cf3cba547500ebcddccd0b501f9e90dae72138` |



一句话：**薄包发给「已经有素材树的人」，全量包发给「只下载不准备环境的人」。**

### 0.1 下载之后只要三步（可直接复制）

```powershell
# 1) 下载 dist\PvZ2SHUTTLE-0.1.0-win64-full.zip（6.35 GB），解开到任意目录（约 30 GB 空间够用）
Expand-Archive .\PvZ2SHUTTLE-0.1.0-win64-full.zip -DestinationPath .\pvz-full

# 2) 安装到你想放游戏的位置（payload 里的 OBB 会在这一步被摆到 data\ 下，不会复制两份）
pwsh -File .\pvz-full\install.ps1 -Target D:\PvZ2SHUTTLE

# 3) 直接玩（不设任何环境变量）
cd D:\PvZ2SHUTTLE
.\PvZ2SHUTTLE.exe --menu content
```

**重复运行是安全的**：第 2 步再跑一次只会补差异文件（`copied=0 unchanged=…`），
`data\` 里已摆好的 OBB 会跳过，`saves\` 与 `progress*.json` **只读不写** ——
装第二遍不会覆盖你的存档。若只想把 zip 里的东西原地跑、不安装，跳过第 2 步，
直接在解压目录里执行 `.\PvZ2SHUTTLE.exe --menu content` 也可以（`install.ps1`
只是把 payload 从 `payload\` 摆到 `data\`，并写一个给 Python 工具链用的 `env.ps1`）。

## 1. 变更前的三条前提

`tools/package.ps1` 原本的行为（逐条读过、未改动）：

1. `assets/` 只装 `ui/` + `MANIFEST_UI.json`（`native/CMakeLists.txt:483-485`），4.66 GB 的 `db/shuttle`
   与 art/audio/lawn/world 全部靠 `PVZ_ASSET_ROOT` 指过去；
2. `-IncludeAssets` 只是往暂存树里挂一条 **junction**，并且在打 zip 时被显式排除
   （`Get-ChildItem … | Where-Object { -not ($_.LinkType -eq "Junction") }`）；
3. `work/obb_packages`、`main.460.com.ea.game.pvz2_shu.obb`、`work/versions/460.1.obb`、
   两份 `.rsbpatch` 从来不在包里，重新生成 content 的人要自己知道这四样在哪。

## 2. 两种包的内容矩阵

实测（2026-11-29，`Get-ChildItem -Recurse -File` 统计）：

| 目录／文件 | 字节 | 文件数 | 薄包 | 全量包 |
|---|---|---|---|---|
| `PvZ2SHUTTLE.exe` | 5.10 MB（5,352,448） | 1 | ✅ | ✅ |
| `content/` | 12.9 MB（13,543,005） | 2,636 | ✅ | ✅ |
| `generated/` | 18.6 MB（19,507,499，含 40 个 `.json`） | 53 | ✅（只 json） | ✅（只 json） |
| 文档 `LICENSES.md`/`README.md`/`CHANGELOG.md`/`NOTICE.md`/`PROGRESS.md` | 4.2 MB 量级 | — | ✅ | ✅ |
| `assets/art` | 26,802,683 | 77 | ❌ | ✅ |
| `assets/audio` | 83,186,771 | 67 | ❌ | ✅ |
| `assets/db`（含 `shuttle/` 与三棵 junction） | **4,885,118,371** | 4,830 | ❌ | ✅ |
| `assets/lawn` | 30,697,458 | 30 | ❌ | ✅ |
| `assets/ui` + `MANIFEST_UI.json` | 24,039,829 + 13,272 | 12 + 1 | ✅ | ✅ |
| `assets/world` | 16,586,981 | 26 | ❌ | ✅ |
| **assets 合计** | **5,066,445,365（4.72 GiB）** | **5,043** | 24.0 MB（只有 ui） | 全量 |
| `payload/main.460.com.ea.game.pvz2_shu.obb` | 2,096,463,872 | 1 | ❌ | ✅ |
| `payload/460.1.obb` | 2,095,579,136 | 1 | ❌ | ✅ |
| `payload/460.1_460.2.rsbpatch` | 2,686,247 | 1 | ❌ | ✅ |
| `payload/460.2_460.9.rsbpatch` | 9,767,076 | 1 | ❌ | ✅ |
| `payload/obb_packages/` | **47,454,112（45.3 MB）** | 2,117 | ❌ | ✅ |
| **payload 合计** | **4,251,950,443（3.96 GiB）** | 2,121 | — | — |
| `install.ps1` | 8,990 | 1 | ❌ | ✅ |

两个必须写进报告的数字（与任务书／口头估计不同）：

- **`payload/obb_packages` 实测 45.3 MB / 2,117 文件**，不是「约 1.4 GB」。
  它是 `work/obb_packages` 的原样拷贝（2117 = `_index.json` + 2116 个 `pkg_XXXX_*.json`，
  每个包 JSON 十几 KB 到几十 KB），实测 `Get-ChildItem -Recurse -File | Measure-Object Length -Sum`
  得 47,454,112 B。`work/obb_packages_460_1` 是 47,440,110 B，同量级。
- **真实素材 4.72 GiB 里 4.66 GiB 是 `assets/db`**（4,885,118,371 B / 4,830 文件），
  其中 `db/shuttle/` 是 1,134 个子目录；`db/plants`、`db/projectiles`、`db/zombies` 三棵是 junction，
  所以复制时必须 `-FollowSymlink`（见 §3.1）。


## 3. `-Full` 的实现

新增参数（全部默认关闭，薄包行为逐字节保持）：

| 参数 | 作用 |
|---|---|
| `-Full` | 打全量包：stage 放 `work/package-full/stage`，zip 名加 `-full` |
| `-AssetRoot <dir>` | 替换素材树（缩样验证用；缺省仍是 `<工作区>/PvZ2SHUTTLE/assets`） |
| `-CompressionLevel <lvl>` | 缺省 `Fastest`（Full）/`Optimal`（薄包） |
| `-VerifyPayload` | 对两份 OBB / 两份补丁做复制后 sha256 对拍 |
| `-KeepStage` / `-KeepExtract` | 保留暂存树 / 解压自检树（排障用） |

### 3.1 素材：真的落地，不再 junction

```powershell
$files = Get-ChildItem -LiteralPath $assetSource -Recurse -File -Force -FollowSymlink
```

`-FollowSymlink` 是必须的：素材树里 `db/plants`、`db/projectiles`、`db/zombies` **本身就是 junction**，
不带它枚举会漏掉这三棵子树。逐个文件复制（而不是 `Copy-Item -Recurse`）换来一个可数的
断言：复制完重新数一遍暂存树的文件数，对不上就抛。

### 3.2 payload：尺寸先对，再复制

四份二进制逐个核对期望尺寸，任何一份不对就停（避免把半截 2 GB OBB 打进 9 GB 的包）：

| 文件 | 期望字节 |
|---|---|
| `main.460.com.ea.game.pvz2_shu.obb`（460.9） | 2,096,463,872 |
| `work/versions/460.1.obb` | 2,095,579,136 |
| `460.1_460.2.rsbpatch` | 2,686,247 |
| `460.2_460.9.rsbpatch` | 9,767,076 |

`obb_packages` 额外要求文件数 ≥ 2000（实测 2117），复制后重新数一遍。

### 3.3 zip：ZipFile + Zip64

薄包仍走 `Compress-Archive -CompressionLevel Optimal`（行为不变）。全量包 9 GB 级，`Compress-Archive`
会先把条目重排、并且依赖 Zip64 支持，这里直接：

```powershell
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Fastest, $false)
```

打完打印 **体积 / 条目数 / 压缩耗时 / sha256**，sha256 同时写 `dist/PvZ2SHUTTLE-<ver>-win64-full-sha256.txt`。

### 3.4 解压后自检（零环境变量）

```powershell
foreach ($n in 'PVZ_ASSET_ROOT','PVZ2_OBB_DIR','PVZ_GENERATED_DIR','PVZ_DATA_VERSION') { 清空 }
[IO.Compression.ZipFile]::ExtractToDirectory($zip, $tmp)
Push-Location $tmp
```

然后在 `$tmp` 里直接跑（不设任何变量）：

1. `--version` → 含 `PvZ2SHUTTLE `；
2. `--menu content --frames 2 --snapshot menu-full.png` → exit 0、输出含 `"choice"`、png > 1000 B；
3. `--run-level content beach_23 --seconds 30` → exit 0、输出含 `beach_23`；
4. `--shop-screen content --frames 2 --snapshot shop-full.png` → exit 0、输出含 `"buyable"`、png > 1000 B；
5. `--news content --frames 2` → **本构建没有这个动词**，见 §5；
6. `generated/` 里 json ≥ 30 个。

其中第 2 条正是任务书点名的那条「证明 assets 就在 exe 旁边」：`assets/ui/font_zh.ttc` 不在 exe 旁边时，
`--menu` 会因为找不到中文字体而失败或退化。

## 4. `install.ps1`（随包分发）

`tools/install.ps1` 会被复制进 zip 根，用户解开后：

```powershell
pwsh -File install.ps1 -Target D:\PvZ2SHUTTLE
```

行为：

1. **复制程序树**（exe / content / generated / assets / LICENSES.md / README 等，排除 `payload/`），
   按「长度 + mtime」判断跳过未变文件，所以第二次运行只补差异；
2. **摆放 payload**：`payload/obb_packages` → `<Target>\data\obb_packages`（逐文件，跳过未变），
   `*.obb` → `<Target>\data\obb`，`*.rsbpatch` → `<Target>\data\patches`。同卷内用 `Move-Item`
   （改名，不复制 2 GB），跨卷才退化成「复制后删源」；摆完删掉 `payload/` 里的副本，
   避免磁盘上同时存在两份；
3. **写 `<Target>\env.ps1`**：
   ```powershell
   $env:PVZ_ASSET_ROOT = '<Target>\assets'
   $env:PVZ2_OBB_DIR   = '<Target>\data\obb_packages'
   ```
   这两个变量**只有 Python 工具链需要**（`tools/contentc/*`、`tools/snapshot_baseline.py` 等）；
   游戏本体不需要 —— 这正是「零环境变量能跑」的含义；
4. **打印下一步命令**（`cd` + `--menu` + `--run-level`），并列出被保留的存档
   （`saves\`、`progress*.json`）。

幂等与安全边界：

- 从不已删除目标目录里的东西，只在缺失或内容不同时写；
- 已有存档（`saves/`、`progress*.json`）只读不写，第二次运行会在汇报里打印「保留已有存档」；
- `-DryRun` 只打印计划；`-NoPayload` 只装程序；`-FromZip <zip>` 在只有 zip、没解压时也能装
  （先 `ZipFile.ExtractToDirectory` 到目标，再摆放）。

## 5. `--news` 缺口（本轮内已由别的任务补上）

验收点名要跑的四条里，`--news` 在本轮**开始时**不存在：

- `PvZ2SHUTTLE.exe --help` 的用法清单里没有 `--news`（`--shop-screen`、`--menu`、`--almanac` 等都在）；
- `native/src` 全文 grep `news` 只命中僵尸 id（`modern_newspaper` 之类），命令行解析里没有；
- 直接执行：`PvZ2SHUTTLE.exe --news content --frames 2` → `error: expected a command and a directory; use --help`，exit 1。

于是自检写成「读 `--help` 再决定」：**有** `--news` 就跑并断言 exit 0，**没有**就打一行
`[gap] --news：这个构建的 CLI 没有 --news（--help 里没有该动词），跳过`。

**结果：缩样那一轮是 `[gap]`，真实全量那一轮已经变成断言并通过。** 期间 `main.cpp` 落了
`--news`（帮助行 `main.cpp:109`、分支 `main.cpp:801`/`897`，屏实现来自 t108 的 `news_view`）：

```
[ok] --news exit=0
```

实际输出（在解压树里、零环境变量）：

```json
{"available":true,"build":{"data":"460.9","version":"0.1.0"},"entries":5,
 "generated":"sha256:a6b9bba40f06fb4e","items":[{"id":"build",…},{"id":"changelog:0:0.1.0",…},…],
 "rendered":true,"screen":"news","source":"CHANGELOG.md"}
```

所以 §0 的四条验收在**最终产物上全部成立**；`[gap]` 这条路径保留在工具里，
以后哪个构建再丢了动词，自检还是如实说「跳过」而不是假装通过。


## 6. 缩样验证（200 MB 抽样素材）

缩样素材树：`work/package-full/sample-assets`，`db/shuttle` 抽 57 个目录 + `index.json` +
`MANIFEST.json`/`README.md`/`_bake_report.json`，art/audio/lawn/ui/world 五条走 junction
（复制时 `-FollowSymlink` 展开），合计 **233 文件 / 210,544,666 B（200.8 MiB）**，
展开后进 stage 的 `assets/` 是 **445 文件 / 373.7 MB**。

命令（首跑用 `-SkipBuild` 复用 `build/package` 的 exe）：

```powershell
pwsh -File tools\package.ps1 -Full -SkipBuild -AssetRoot 'D:\OneDrive\文档\pvz_shuttle\work\package-full\sample-assets' -KeepStage -KeepExtract
```

### 6.1 打包结果

| 项 | 实测 |
|---|---|
| stage `assets/` | 445 个文件 / 373.7 MB |
| payload 复制 | `main…obb` 1.95 GB / 2.1 s、`460.1.obb` 1.95 GB / 2.6 s、两份补丁 2.6 MB + 9.3 MB、`obb_packages` 2,117 文件 / 45.3 MB / 50.5 s |
| `install.ps1` 进 stage | 8,990 B |
| zip | `dist/PvZ2SHUTTLE-0.1.0-win64-full.zip` **4,697,755,804 B（4.38 GiB）**，**5,249 条目**，压缩 **261.5 s** |
| sha256 | `499c8dd30e66a0174d6de7fdcece10b24ce76facd9022c6af7030c440fc9ab89`（同步写 `dist/PvZ2SHUTTLE-0.1.0-win64-full-sha256.txt`） |
| `payload/` 未安装形态 | 2,121 个文件 / 3.96 GB |

### 6.2 解压自检（清空四个环境变量，解压 54.0 s 到 `D:\Temp\User\pvz-full-52bc394b`）

```
--version exit=0
--menu content --frames 2 --snapshot menu-full.png  exit=0  png 43,630 B
--run-level content beach_23 --seconds 30           exit=0
--shop-screen content --frames 2 --snapshot shop-full.png exit=0 png 83,985 B
[gap] --news：这个构建的 CLI 没有 --news（--help 里没有该动词），跳过
generated/ 40 个 json
```

`--menu` 出的 43,630 B 与 D5 截图基线里 `menu` 场景的 43,630 B **完全一致**（同一份 assets/、
同一个 exe），这是「素材真的在包里、字体也在」的旁证。

### 6.3 用 `install.ps1` 装到另一个目录（真机，exit 0）

```
复制 3130 个文件（408.8 MB），跳过未变 0 个
obb_packages -> data\obb_packages（复制 2117，未变 0）
460.1.obb / main.460.com.ea.game.pvz2_shu.obb -> data\obb\
460.1_460.2.rsbpatch / 460.2_460.9.rsbpatch -> data\patches\
复制 5247 个文件 / 454.1 MB；未变 0 个；搬运 payload 4 项
payload/ 已从源删除（Test-Path = False）
```

目标 `D:\Temp\User\pvz-install` 顶层：`assets content data generated env.ps1 install.ps1
PvZ2SHUTTLE.exe LICENSES.md README.md CHANGELOG.md NOTICE.md PROGRESS.md`。

### 6.4 安装目录里零环境变量跑（清空 `PVZ_ASSET_ROOT`/`PVZ2_OBB_DIR`/`PVZ_GENERATED_DIR`/`PVZ_DATA_VERSION`）

| 命令 | 结果 |
|---|---|
| `--version` | `PvZ2SHUTTLE 0.1.0` / `data 460.9` |
| `--menu content --frames 2 --snapshot menu-installed.png` | exit 0、`{"choice":"worldmap"}`、**43,630 B**（与自检同 sha 大小） |
| `--run-level content beach_23 --seconds 30` | exit 0、`status=playing`、`hash 0x75e4dc50b3e9228a`、`tick 1800`、`sun 550` |
| `--shop-screen content --frames 2 --snapshot shop-installed.png` | exit 0、`{"buyable":478,…,"rows":585,"pages":60}`、**83,985 B** |

### 6.5 幂等复跑（同一个 `install.ps1` 再跑一次）

```
复制 0 个文件（0.0 MB），跳过未变 3130 个
（包里没有 payload/，只装程序）
保留已有存档：progress.json
```

预置的 `progress.json` = `{"version":7,"coins":123,"note":"do not touch"}`：
sha256 `81D24CB0A83CDD892EEE025ADA6B25D46E81D70D9ED358B8DD1B8BABC9891B98` **前后一致**，
内容逐字节未变 —— 「重复运行不破坏存档」是实测，不是设计意图。


## 7. 真实全量包（最终产物）

命令（在仓库根，2026-11-29 18:02:40 起，18:32:01 结束 —— **整轮约 29 分钟**）：

```powershell
pwsh -File tools\package.ps1 -Full -VerifyPayload -KeepExtract
```

### 7.1 各阶段实测

| 阶段 | 读数 |
|---|---|
| 配置 + 构建（`--clean-first`，SDL3 3.2.28 / SDL3_image 3.2.4 / freetype 从源码） | 成功；`PvZ2SHUTTLE.exe` **5,397,504 B** |
| install 到 `work/package-full/stage` | `content/`（2,636 文件）+ `generated/*.json`（40）+ 文档 + `LICENSES.md` 4,000 B |
| 复制全量 assets | **5,043 个文件 / 4.72 GB** |
| payload 复制（`-VerifyPayload` 逐份 sha256 对拍） | 见下表 |
| `obb_packages` | 2,117 个文件 / 45.3 MB，**39.4 s**（复制后重新数：2117 == 2117） |
| `install.ps1` 进 stage | **8,978 B**（与 `tools/install.ps1` 同 sha256） |
| zip（ZipFile + Zip64 + Fastest） | **6,816,458,108 B（6.35 GiB）/ 9,847 条目 / 398.1 s** |
| sha256 | `79ef46687dd48d2230371be921cf3cba547500ebcddccd0b501f9e90dae72138`（写进 `dist/PvZ2SHUTTLE-0.1.0-win64-full-sha256.txt`） |
| 暂存树清理 | `已删 …work/package-full/stage（8.71 GB）` |

payload 四份的复制后 sha256（源 == 目标，`-VerifyPayload` 不过就 throw）：

| 文件 | sha256 |
|---|---|
| `main.460.com.ea.game.pvz2_shu.obb` | `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be` |
| `460.1.obb` | `b0173af535fd0b596f2b928ff43f755482cc2b1498136d12c20f5405cf28f371` |
| `460.1_460.2.rsbpatch` | `883de017bc25344f0a447e9e590629d1be24da4bb6b4282251289a6243785c38` |
| `460.2_460.9.rsbpatch` | `ea33447973bd049b8d1df188f6b5cd8ddac624306e0fc8a1a0931a14a0faf897` |

### 7.2 无源码树冒烟（解压 40.5 s 到 `D:\Temp\User\pvz-full-70a42005`，清空四个环境变量）

```
assets 5043 个文件 / 4.72 GB
[ok] --version exit=0
[ok] --menu --frames 2 exit=0  png 43,630 B
[ok] --run-level beach_23 --seconds 30 exit=0
[ok] --shop-screen --frames 2 exit=0  png 83,985 B
[ok] --news exit=0
[ok] generated/ 40 个 json
payload/ 未安装形态：2121 个文件 / 3.96 GB
```

`--news` 这次是**断言**而不是 `[gap]`（`main.cpp` 侧已落地，见 §5）。

### 7.3 用包里的 `install.ps1` 装到干净目录（真机，exit 0）

```
复制 7728 个文件（4,866.9 MB），跳过未变 0 个
obb_packages -> data\obb_packages（复制 2117，未变 0）
460.1.obb / main.460.com.ea.game.pvz2_shu.obb -> data\obb\
两份 .rsbpatch -> data\patches\
复制 9845 个文件 / 4,912.2 MB；未变 0 个；搬运 payload 4 项
payload/ 已从源删除
```

目标 `D:\Temp\User\pvz-real-install`：`assets`（5,043 文件 / 4.72 GB）、`content`、`data/{obb,patches,obb_packages}`、
`generated`、`PvZ2SHUTTLE.exe`、`env.ps1`、`install.ps1`、文档。

### 7.4 安装目录里零环境变量跑（清空 `PVZ_ASSET_ROOT`/`PVZ2_OBB_DIR`/`PVZ_GENERATED_DIR`/`PVZ_DATA_VERSION`）

| 命令 | 结果 |
|---|---|
| `--version` | `PvZ2SHUTTLE 0.1.0` / `data 460.9` |
| `--menu content --frames 2 --snapshot z-menu.png` | exit 0、`{"choice":"worldmap"}`、**43,630 B** |
| `--run-level content beach_23 --seconds 30` | exit 0、`status=playing`、`hash 0x75e4dc50b3e9228a`、`tick 1800`、`sun 550`、`spawned 2` |
| `--shop-screen content --frames 2 --snapshot z-shop.png` | exit 0、`{"buyable":478,…,rows 585,pages 60}`、**83,985 B** |
| `--news content --frames 2` | exit 0、`{"available":true,…,entries 5,rendered:true,screen:"news",source:"CHANGELOG.md"}` |

### 7.5 幂等复跑（同一个 `install.ps1` 再跑一次）

```
复制 0 个文件（0.0 MB），跳过未变 7728 个
（包里没有 payload/，只装程序）
保留已有存档：progress.json
```

预置 `progress.json`（`{"version":7,"coins":123,"note":"do not touch"}`）的 sha256
`81D24CB0A83CDD892EEE025ADA6B25D46E81D70D9ED358B8DD1B8BABC9891B98` **前后一致**。

### 7.6 包内安装器与仓库一致

```
zip 内 install.ps1  sha256=095f027e86ed9ce99ad24b05cc658c0f27611e26768377e46ca62a894cc7cb1d  (8,978 B)
repo tools/install.ps1 sha256=095f027e86ed9ce99ad24b05cc658c0f27611e26768377e46ca62a894cc7cb1d
match=True          zip 条目数=9847
```

即：分发出去的 `install.ps1` 就是修过 §8.2 那个 bug 的版本，不是缩样阶段的旧件。


## 8. 踩坑

### 8.1 CMake 把 junction 的 `ui` 装成了**绝对符号链接**

首跑在「复制全量 assets」这一步挂掉：

```
Copy-Item : The filename, directory name, or volume label syntax is incorrect.
: '…\work\package-full\stage\assets\ui\app_icon.ico'
```

查 `stage\assets\ui`：

```
Mode  LinkType      Target
d---- SymbolicLink  \??\D:\OneDrive\文档\pvz_shuttle\PvZ2SHUTTLE\assets\ui
```

来源是 `native/CMakeLists.txt` 的 `install(DIRECTORY "${PVZ_ASSET_SOURCE}/ui" DESTINATION assets)`：
当 `<素材树>/ui` 本身是指向别处的链接时，CMake 把**链接原样**装进 stage，而且写成 `\??\` 前缀的
绝对链接；往这种链接里面 `Copy-Item` 就是上面那条错（`art`/`audio`/`db`/`lawn` 是正常目录，没事）。

修法（`package.ps1`）：复制全量 assets 之前先把 `stage\assets` 清干净，并且**只删链接本身、不跟进去删源**：

```powershell
if (Test-Path -LiteralPath $destAssets) {
    foreach ($item in (Get-ChildItem -LiteralPath $destAssets -Force)) {
        if ($item.LinkType) {
            if ($item.PSIsContainer) { [IO.Directory]::Delete($item.FullName, $false) }
            else                     { [IO.File]::Delete($item.FullName) }
        } else { Remove-Item -LiteralPath $item.FullName -Recurse -Force }
    }
}
```

顺带把「逐文件 `Test-Path` 父目录」改成「先建全部目录、再复制文件」，4830 个 `db` 文件下省掉几千次
stat。

### 8.2 PowerShell 变量名**大小写不敏感**，`$destination` 就是参数 `$Destination`

`install.ps1` 的 `Copy-Tree` 首版：

```powershell
param([string]$Source, [string]$Destination, ...)
foreach ($file in $files) {
    $relative    = $file.FullName.Substring($Source.Length).TrimStart('\','/')
    $destination = Join-Path $Destination $relative      # ← 这一行把参数本身改掉了
```

`$destination` 与 `$Destination` 是**同一个变量**，于是每轮循环都把 dest 指向上轮的完整路径，
第二个文件开始 dest 变成 `…\pvz-install\CHANGELOG.md\install.ps1`，第 N 个文件就是几百层拼接：

```
Could not find a part of the path
'D:\Temp\User\pvz-install\CHANGELOG.md\install.ps1\LICENSES.md\menu-full.png\NOTICE.md\…\shuttle_DeepseaFish\atlas.json'
```

用最小复现脚本 `D:\Temp\User\_ct.ps1` 证实后，把局部变量改名为 `$destPath` 就好了。
同类风险：`Move-ItemQuiet` 里也有 `$Destination` 参数，检查过只读不改。

**这个 bug 进过缩样那一轮的 zip**（`4,697,755,804 B` / sha256 `499c8dd3…c9ab89`，§6.1）——
发现方式正是「拿解压树跑 install.ps1」。最终产物（§7.6）已核对包内 `install.ps1`
与仓库修后版本 sha256 一致，所以对外分发的不是带 bug 的那份。

### 8.3 `-AssetRoot` 的相对路径按**仓库根**解析，不是按当前目录

`package.ps1` 开头 `Set-Location $root`，所以 `-AssetRoot work\package-full\sample-assets` 会被解释成
`<repo>\work\package-full\sample-assets`：

```
找不到素材树 D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc\work\package-full\sample-assets
（至少要有 ui/font_zh.ttc，或 MANIFEST_UI.json）
```

`-AssetRoot` 一律给绝对路径。

### 8.4 不带 `-FollowSymlink` 会静默漏掉 `db` 的三棵子树

`assets/db/plants`、`db/projectiles`、`db/zombies` 是 junction。`Get-ChildItem -Recurse -File`
默认不跟进去 —— 包能打成功、能跑，但 `db` 里少三棵子树，直到某次渲染缺图才暴露。
现在强制 `-FollowSymlink`，并在复制后**重新数一遍文件数**对账。

### 8.5 统计对象被累计值污染（`复制 N，未变 M` 打出累计数）

`Copy-Tree` 原来直接往全局 `$stats` 累加并打印 `$stats.copied`，两处调用点于是都打出「总共复制了多少」。
改成函数返回 `[pscustomobject]@{copied;unchanged;bytes}`，调用点各用自己的对象，全局 `$stats`
只用于最后一行汇总。

### 8.6 `--news` 这个动词不存在（见 §5）

自检没有因此判红，但也没有假装通过：它读 `--help`，没有该动词就打印 `[gap] …跳过`，
并在报告里留档。等 `main.cpp` 侧补上，自检自动升级成断言。


## 9. 复现

```powershell
# 薄包（行为未变）
pwsh -File tools/package.ps1 -SkipBuild

# 缩样验证：素材只放 200 MB（db/shuttle 抽样 57 个目录，art/audio/lawn/ui/world 走 junction）
pwsh -File tools/package.ps1 -Full -AssetRoot D:\...\work\package-full\sample-assets -KeepStage

# 真实全量包（约 30 分钟）
pwsh -File tools/package.ps1 -Full -VerifyPayload
```

薄包的回归核对（本轮实跑，`-OutDir` 指到别的目录以免覆盖既有产物）：

```powershell
pwsh -File tools/package.ps1 -SkipBuild -OutDir dist\thin-check
```

结果 exit 0、`zip 22.0 MB / 2695 条目 / 45.0 s`、sha256 `8d69d170…b7564`、四条冒烟全 `[ok]`。
**它不等于仓库里 2026-11-25 那份 21,863,756 B**（`5789cab5…`），因为这一个月的 `content/`、
`generated/` 与 exe 都变了 —— 差异来自输入，不是打包逻辑；薄包仍然只装 `assets/ui`、
仍然 `Compress-Archive -CompressionLevel Optimal`、仍然排除 junction。

装好的目录里怎么手动验证幂等：

```powershell
'{"version":7,"coins":123,"note":"do not touch"}' | Set-Content .\progress.json -Encoding utf8 -NoNewline
pwsh -File ..\pvz-full\install.ps1 -Target .
# 期望：复制 0 个文件 / 未变 7728 个 / 保留已有存档：progress.json，且 progress.json 字节不变
```


## 10. 范围声明

- 改动只在 `tools/package.ps1`、`tools/install.ps1`（新）、`docs/reviews/2026-11-27-installer.md`、
  `docs/PARITY_BASELINE.md`（新增一节）、`work/`、`dist/`；
- 未改 `native/src/**`、`content/**`、其它 generated 产物、`check_all.ps1`；
- 未 commit；
- `--news` 需要 `native/src` 侧改动，不在本任务写作用域内（见 §5）。
