# PvZ 2 SHUTTLE — Windows / macOS 复刻版

《植物大战僵尸 2：SHUTTLE 版》（粉丝自制版本，原作 Android APK `com.ea.game.pvz2_shu` v26.10.1）
的 **Windows / macOS 原生复刻**：用 Python + pygame 重建了 SHUTTLE 启动器、主菜单、世界地图、关卡战斗、
植物 / 僵尸图鉴与设置存档，并直接使用从 PvZ2 线上资源包提取的真实美术、骨骼动画和数值数据。

提供三种发布形式：Windows 安装程序、Windows 免安装压缩包、macOS 通用版（同一个 App 同时支持
Apple Silicon 与 Intel，无需安装 Python）。

> 本项目是同人复刻 / 移植，仅供学习交流，请勿用于商业用途。
> PvZ 系列版权归 EA / PopCap 所有，SHUTTLE 版归其作者所有。

## 当前内容（26.10.1 复刻版）

| 模块 | 内容 |
|---|---|
| 世界 | **12 个**：前院、神秘埃及、海盗港湾、狂野西部、未来世界、黑暗时代、海滩、失落之城、中国园林、洛城风云、月虹市场、王朝 |
| 关卡 | **120 关**（每世界 10 关；王朝含白天/夜晚与 Boss 关） |
| 植物 / 僵尸 | **62 植物 / 55 僵尸**（含 26.10.1 暗物质火龙果与王朝皇家僵尸） |
| 战斗 | 5×9 草坪、阳光、小推车、元素反应（蒸发/融化/冻结/感电/超导/超载/扩散）、植物养料 |
| 星章 | 每关 3 枚（通关 / 不损失小推车 / 击杀等），存入存档 |
| 特殊模式 | 砸罐子（45 关）、生存无尽（12 世界）、僵尸博士（7 个）、商店（23 件）、禅境花园（8 盆） |
| 其他 | 卡组选择（2–9 张）、图鉴、设置、金币、自动更新检查 |

进入方式：主菜单 →「更多玩法」→ 选择模式；关卡开始前会进入卡组选择界面。

## 为什么是复刻而不是直接运行 APK

原 APK 不是完整游戏，而是一个**加壳的在线客户端**：

- `classes.dex` 被 SecShell 加密，真实 Java 代码不可静态还原；
- 游戏内容（RSB / OBB）不随 APK 分发，由 Glu 在线服务下发；SHUTTLE 的 CDN 只提供 RTON 补丁；
- 引擎 `libPVZ2.so` 为 **ARM64**，本机没有可用的 Android 虚拟化（VT-x 关闭）。

因此这里按“复刻 + 移植”实现：用真实数据 / 美术重建一个 Windows 上可直接游玩的版本。

## 快速开始

**Windows（推荐安装程序）**

- 双击 `dist\PvZ2SHUTTLE-Setup-26.10.1.exe`，按向导安装（默认装到当前用户目录，无需管理员权限），
  安装完成后从桌面 / 开始菜单启动；
- 也可解压免安装的 `dist\PvZ2SHUTTLE-Windows.zip`，直接双击 `PvZ2SHUTTLE.exe`。

**macOS（Intel / Apple Silicon 通用）**

- 解压 `work\mac\PvZ2SHUTTLE-26.10.1-macOS-universal.zip`；
- 双击 `Install PvZ2SHUTTLE.command`（或「安装 PvZ 2 SHUTTLE.command」）安装到「应用程序」并启动；
  首次打开若被系统拦截，请右键 → 打开；
- 也可直接双击包内的 `PvZ2SHUTTLE.app` 免安装运行；
- 存档位置：`~/Library/Application Support/PvZ2SHUTTLE/save.json`。

**源码运行**：`run.bat`，或
`C:\Users\xiemu\.dsh\dsh-runtimes\dsh-next-primary-runtime\dependencies\python\python.exe main.py`

首次启动会显示 SHUTTLE 闪屏，然后进入复刻的启动器。

## 已实现内容

| 模块 | 说明 |
| --- | --- |
| SHUTTLE 启动器 | 复刻 APK `HomeActivity`：通知中心 / 最新版本热点、真实 26.10.1 更新公告、高视角 / 高画质 / 速度设置、前往更新 / 开始游戏、页脚版本与 `pvz2shuttle.cn` |
| 主菜单 | 冒险模式 / 植物与僵尸图鉴 / 设置 / 退出，园丁档案（金币、通关进度） |
| 世界地图 | 8 个世界（前院、神秘埃及、海盗港湾、狂野西部、未来世界、黑暗时代、神秘海滩、失落之城），每世界 10 关；通关解锁下一世界，进度自动存档 |
| 战斗 | 5×9 草坪、阳光经济与天降阳光、种子卡冷却、铲子、小推车、波次与旗帜波、暂停 / 加速、胜负结算与重玩 |
| 元素反应 | SHUTTLE 26.10.1 机制：蒸发 / 融化 / 冻结 / 感电 / 超导 / 超载 / 扩散，按官方公告倍率结算并显示附着图标与反应文字 |
| 植物 | 31 种（豌豆射手、向日葵、坚果墙、土豆地雷、寒冰射手、双重射手、回旋镖射手、卷心菜投手、大嘴花、大喷菇、火炬树桩、樱桃炸弹、火爆辣椒、倭瓜、三线射手、玉米投手、西瓜投手、冰西瓜、地刺、星星果、高坚果、棱镜草、菜问、双胞向日葵、机枪射手、裂荚射手、冰冻生菜、阳光菇、导向蓟、伞叶） |
| 僵尸 | 24 种（普通 / 路障 / 铁桶 / 旗帜、木乃伊、海盗、牛仔、未来、黑暗、海滩、冰河、失落、功夫、八零年代、恐龙、巨人、橄榄球、读报、撑杆跳），护甲独立血量 |
| 动画 | DragonBones 5.5 骨骼动画播放（Idle / Walk / Eat / Death / Shoot 等），真实 PvZ2 拆件与 AVIF 贴图 |
| 图鉴 | 植物 / 僵尸图鉴，12/页网格 + 详情面板，中文介绍与真实数值（僵尸生命含护甲） |
| 设置 / 存档 | 高视角、高画质、速度、音乐 / 音效开关即时生效；`save.json` 自动保存 |
| 音频 | 19 首 PvZ2 原声（菜单 / 8 个世界 intro+loop / 胜利 / 失败）+ 游戏内音效 |
| 更新检查 | 启动器后台读取 SHUTTLE 官方 `czok.json` 显示版本状态（无网络时静默） |

## 操作

- 鼠标：点击卡片选植物 → 点击草坪格种植；点击阳光收集；点击铲子再点植物铲除；
- 快捷键：`1`~`9` 选卡、`Esc` 暂停 / 返回、`F` 加速、`M` 静音、`Tab` / `←` `→` 图鉴切换、`Enter` 重玩；
- 胜利条件：坚持到最后一波并清场；失败：小推车用尽后僵尸越过左侧防线。


## 完整版更新（2026-11-10）

- **26 个世界、1809 个关卡**（全部 SHUTTLE 普通关；34 个夜晚关、34 个 Boss 关）
- **植物融合实验室**：85 条 OBB 配方、147 株植物（42 株融合产物带独立数值与图鉴）
- **僵尸博士**：26 个世界各一位，血量 66%/33% 触发三阶段（提速/啃咬/召唤）
- **商店 2.0**：585 件商品，4 分类页签（种子包 81 / 道具 459 / 货币 20 / 礼包 25）
- **禅境花园 2.0**：8 盆 4×2、四阶段生长、浇水加速、成熟收获（金币/养料/种子/宝藏）
- **特殊战场**：6×10 动态棋盘与矿车（功夫/西部共 10 关已启用）
- **26 世界轮播地图**：左右切换、世界详情 5 列关卡网格分页、每 10 星 1 把钥匙解锁

## 26.10.1 OBB 数据升级

SHUTTLE 的实际游戏内容不在 APK 里，而在 `main.460.com.ea.game.pvz2_shu.obb`（约 1.95 GB）。
本项目已经解析了这个 OBB 并把真实内容接入复刻版：

- OBB 采用 1BSR/RSG v4 容器（RSG 数据流为 Zstandard），我们从包内解出 4310 个资源组、25 个世界包；
- 其中的 `PACKAGES` 组按 4 KiB 对齐切分出 **2116 个 RTON 包**，解码后得到 **1809 个关卡定义**、1424 个僵尸类型、319 个植物类型、20898 条波次数据；
- 8 个世界共 **80 关**现在直接取自 OBB 的真实 `StageModule`（ModernStage / EgyptStage / PirateStage / WestStage / FutureStage / DarkStage / BeachStage / LostCityStage），波次构成、旗帜波、出怪行号与卡组都来自原包；
- 新增 26.10.1 植物 **暗物质火龙果**（`DarkMatterDragonfruit`，DragonBones 美术从线上资源包烘焙），每世界第 10 关卡组可直接选它；
- 植物/僵尸数值、关卡标题（含 SHUTTLE 自己的 “SHUTTLE - AE - Day N” 命名）与中文文本来自 `LawnStringsData` 与 `PlantLevelStats`。

> 复刻版仍是 Python 实现的玩法引擎：特殊僵尸（如海鸥、章鱼、矿工）会映射到现有 24 种僵尸模型，地形机关、
> 无尽模式与 PvP 暂未实现；自定义世界（嘉年华、平安京、天空城等）的关卡数据已解出，但美术与入口尚未接入。

## 目录结构

```
PvZ2SHUTTLE/
  main.py                入口
  game/                  游戏代码（app / assets / data / save / dragonbones / engine / screens）
  content/               植物、僵尸、世界、关卡、图鉴、公告数据（JSON）
  assets/                ui / db 骨骼动画 / world 地图 / lawn 草坪 / audio 音频
  tools/                 素材提取、内容生成、打包、自检脚本
  tests/                 引擎 / 界面 / 动画 / 集成测试
  work_out/              开发期截图与渲染输出
```

## 开发与打包

```powershell
# 资源与内容自检
<python> tools\validate_all.py

# 测试（无窗口）
$env:SDL_VIDEODRIVER="dummy"; $env:SDL_AUDIODRIVER="dummy"
<python> tests\test_dragonbones.py
<python> tests\test_engine.py
<python> tests\test_screens.py
<python> tests\test_integration.py

# 截图
<python> tools\screenshot.py

# 打包 exe（PyInstaller）
powershell -ExecutionPolicy Bypass -File tools\build_exe.ps1
```

```powershell
# Windows 安装程序（Inno Setup 6.x，需先安装 ISCC）
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" installer\PvZ2SHUTTLE.iss

# macOS 通用版（两套 CPython 运行时 + universal2 pygame，打包为 .app + zip）
<python> work\mac\build_mac_app.py
```

构建产物：
- `dist\PvZ2SHUTTLE\`（文件夹版）、`dist\PvZ2SHUTTLE-Windows.zip`（免安装）、
  `dist\PvZ2SHUTTLE-Setup-26.10.1.exe`（Windows 安装程序）；
- `work\mac\PvZ2SHUTTLE-26.10.1-macOS-universal.zip`（macOS Intel + Apple Silicon 通用包）。

## 素材与数据来源

- 启动器界面与图片：SHUTTLE APK（`bg_home.jpg`、`launcher.png`、图标、`activity_home.xml` 布局）
- 公告文本：`pvz2shuttle.cn` 官方新闻接口（`news/index.json` + 中文正文）
- 植物 / 僵尸美术、骨骼动画、草坪、世界地图、关卡与数值：Gardendless（`play.pvzge.com`）Cocos
  线上资源包，通过游戏自身引擎 + CDP 提取（脚本见 `tools/bake_*.py`，中间数据在 `work/`）
- 音乐 / 音效：PvZ2 原声（Fandom 植物大战僵尸 Wiki `Music (PvZ2)` 页面、游戏音频资源）

## 已知限制（与原版差异）

- 这是复刻而非原版引擎：没有种植食物（Plant Food）、禅境花园、商店 / 内购、联网活动；
- 部分植物的特殊机制做了简化（如棱镜草消耗阳光连射、玉米投手的黄油概率等按近似实现）；
- 护甲僵尸的护甲血量与数值真实，但护甲美术未单独渲染（骨骼里护甲是独立 armature，脱离父子骨骼会错位）；
- 世界地图节点与背景为素材提取重绘，不等同原版 SHUTTLE 的完整大地图交互；
- macOS 版在 Windows 上交叉组装（未在 Mac 实机验证），App 未经 Apple 签名 / 公证，
  首次启动需右键打开或由安装脚本移除隔离标记；启动脚本根据 `uname -m` 自动选择 arm64 / x86_64 运行时。

## 致谢

- SHUTTLE 版作者（李子、华人天下游等）与 PvZ2 模组社区
- Gardendless / PvZ2 资源提取社区
- 所有 PvZ2 素材的原作者 PopCap / EA

## P0 更新：18 世界 · 615 关 · 世界轮播 · 踏雪寻梅

- **世界扩充到 18 个**：前院、神秘埃及、海盗港湾、狂野西部、未来世界、黑暗时代、神秘海滩、失落之城、冰河世界、功夫世界、恐龙危机、摇滚年代、摩登世界、天空之城、中国园林、洛城风云、月虹市场、王朝。
- **关卡扩充到 615 关**：直接取自 OBB 真实 `StageModule`（含 boss 普通关 34 个、夜晚关 52 个），每世界 10–58 关；`content/stars.json` 对应 615 关三星条件。
- **世界轮播界面**：左右切换世界大卡，显示进度/星章/难度；点击进入世界详情，5 列关卡网格 + 分页；关卡点击进入卡组选择（`app.open_seed_chooser`）。
- **钥匙系统**：每累计 10 颗星获得 1 把钥匙；顺序链上第一个未解锁世界可用钥匙解锁（`SaveData.keys`）。
- **官方草坪对齐**：14 个官方世界的草坪按 9×5 棋盘精确对齐（前院/埃及/海盗/西部/未来/黑暗/海滩/失落之城/冰河/功夫/恐龙/摇滚/摩登/天空），天空之城为程序化云砖合成；4 个自定义世界使用自带草坪。
- 音乐：新增 6 个官方世界复用现有音轨（冰河→黑暗、功夫→中国园林、恐龙→海滩、摇滚/摩登→前院、天空→未来）。

## 新增世界：中国园林 / 洛城风云 / 月虹市场

本次更新把工作区 `Renders\` 与 `Music\` 中的最新素材接入复刻版：

| 世界 | 关卡来源（OBB StageModule） | 草坪 / 世界图 | 音乐 |
|---|---|---|---|
| 中国园林 Chinese Garden | ChineseGardenStage / UB / DMG | 官方键艺 + 夜色庭院石板合成 | ChineseGarden MainPath / ThmedMap |
| 洛城风云 Los Santos Vice | GTAStage / UB / DMG | Los Santos Vice Lawn 原图 | GTA MainPath |
| 月虹市场 Lunar Rainbow Market | MarketNightsStage / UB / DMG | Lunar Rainbow Market Lawn 原图 | LRM MainPath |

- 每个世界 10 关，共 110 关；关卡波次、卡组、标题仍来自 OBB 的真实关卡数据（标题如“中国园林 - 第 3 天”“洛城风云 - 第 3 天”“月虹市场 - 第 3 夜”）。
- 新增 11 种植物（栀子花、茉莉、鱼雷果、海土豆雷、接骨木屏障、天堂鸟、虞美人、丝兰卫士、秋海棠、薯片、导弹吐司）与 24 种僵尸（园林/帮派/发条/机械/飞人系列），全部使用 `Renders` 立绘（静态图，带浮动/行走/进食/死亡动画）；护甲僵尸按剩余护甲切换立绘。
- 音乐由 `Music` 的 FLAC 转成 OGG（ffmpeg/libvorbis），每世界 intro + loop。
- 图鉴扩充到 42 植物 / 48 僵尸；世界地图新增 3 个节点（解锁顺序：失落之城 → 中国园林 → 洛城风云 → 月虹市场）。
- 素材来源：用户提供的 SHUTTLE 官方渲染图与音乐；草坪合成脚本 `tools/import_renders.py`，内容脚本 `tools/add_new_worlds_content.py`。

## 故障排查

- **启动后显示“xxx 加载失败”**：打包版会把异常写入程序目录下的 `crash.log`，错误界面底部也会显示日志路径。请把该文件内容反馈。
- **自检**：在命令行运行 `PvZ2SHUTTLE.exe --selftest`，会在程序目录生成 `selftest.log`，逐项检查启动器、菜单、世界地图、图鉴、设置与关卡能否加载。
- **安装器静默安装**：`PvZ2SHUTTLE-Setup-26.10.1.exe /VERYSILENT /CURRENTUSER`（不带 `/CURRENTUSER` 时可能停在安装范围选择对话框）。
