# PvZ 2 SHUTTLE 原生客户端基础

> **第十六轮：工具/测试修复及原版表名证据已核验。** [报告](../docs/audits/2026-11-17-windows-verification-16.md)、[计划](../docs/superpowers/plans/2026-11-17-windows-validation-followup-16.md)。本轮OBB158/dev49、核心定向8/桌面定向3通过；仅重编译启动测试，产品/数据未变，30/39及包编译保留第十五轮。egypt5→egypt_6表名归属新增证据，5556当前离线；剩余来源合同/完整原版和实际Windows安装仍未验。

> **2026-11-17当前验证：** [第十二轮报告](../docs/audits/2026-11-17-windows-verification-12.md)、[当前计划](../docs/superpowers/plans/2026-11-17-windows-validation-followup-12.md)；核心29/29、桌面38/38、OBB115/115、开发工具46/46通过。data460.9不变，ZIP普通路径/双文件ID/激活路径子项已过，可信锚和剩余路径边界及原版整关仍open。

> **当前已切换data460.9基线：** [切换记录](../docs/audits/2026-11-16-data4609-baseline-switch.md)、[当前计划](../docs/superpowers/plans/2026-11-16-windows-validation-followup-4609.md)。29/29、38/38、最终OBB110/110、dev34/34通过，新ZIP/Setup已编译；原版compared0和真实安装验收仍open，旧460.1保留历史。

> **2026-11-16第十一轮Windows进度：** 29/29、38/38、OBB105/105、dev默认28/28通过；编码/stage已测边界、full基本合同和显式scope子项关闭。ZIP输出/逐ID定位/完整源边与原版compared0仍开放；设备在线但460.9与旧基线不同。见[新报告](../docs/audits/2026-11-16-windows-verification-11.md)、[当前计划](../docs/superpowers/plans/2026-11-16-windows-validation-followup-11.md)。

> 后续实施统一从[AI接手入口](../NEXT_AI_START_HERE.md)及[完整执行图](../docs/superpowers/plans/2026-11-12-complete-replica-execution-map.md)开始。不要按下面历史段落的旧计数重新实施已完成的基础。

**当前状态（2026-11-12）：** 作用域来源图及 196 关轨道数据已重建，排队发射/整行攻击边界及需求加载漏洞已修复；新增 C++ RTON 读取、Android 档案格式审计，以及关卡入口表（`content/native/entrypoints.json`：1,809 条，导入 1,646 / 重建 163）。原生 23/23、桌面 30/30；2116 个文档和真实 PlayerInfo 的独立比较零差异。关卡审计 parsed 1809 / initializable 1797 / mechanism 0 / compared 0，仍未完成同版复刻。模块能力改由 `content/native/capabilities.json` 的 115 条合同决定（实现 5 / 部分 4 / 仅数据 1 / 未实现 105）；原始波次已抽出 `content/native/waves.json`（1,713 关有 `WaveManagerProperties`、8,140 个非生成动作未实现、781 个僵尸别名中引擎只认识 19 个），因此 `wave_manager` 记为「仅数据」而不是已实现；审计同时给出 `levels_by_worst_module`：未实现 1,792、仅部分模块 13、无声明模块 4。详见[最新复验与实施状态](../docs/audits/2026-11-12-fidelity-status.md)及[持续实施计划](../docs/superpowers/plans/2026-11-11-verification-to-release.md)。以下 11-11 记录是历史背景。

2026-11-11 参考环境已配置：官方 ADB、雷电实际运行同版 APK/OBB、Craft/Ghidra/JADX/Apktool 及 ProcDump/CDB 已验证。入口与命令见 [开发工具](../tools/dev/README.md)，版本组合与本地证据见 [环境记录](../docs/audits/2026-11-11-reference-environment.md)。后续按[参考采样与数据修复计划](../docs/superpowers/plans/2026-11-11-reference-capture-and-data-repair.md)推进；工具就绪不表示下述数据或战斗缺陷已解决。

最新数据核对发现自制 RTON 解码链存在零值/有符号整数/空引用语义错误，影响部分派生配置；原始 APK/OBB 与独立 JSON 已具备并核验。先按[数据可信度恢复计划](../docs/superpowers/plans/2026-11-11-data-fidelity-recovery.md)修复基础，当前成熟度不以初始化或机制计数判定。工具和参考信息缺口见[数据核对报告](../docs/audits/2026-11-11-data-crosscheck.md)。

2026-11-11 第三轮审核：奖励卡选择和复制占位等已有修复。本轮逻辑首次 13/14（进度测试异常退出，单项重跑 5 次通过但根因未定），桌面 21/21；不能报告全绿。新增来源移除后排队弹体仍发射、整行攻击跨排伤害 Boss 两项边界问题。详见[第三轮审核](../docs/audits/2026-11-11-native-third-audit.md)、[新实施计划](../docs/superpowers/plans/2026-11-11-post-third-audit-plan.md)及[整体计划](../docs/superpowers/plans/2026-11-11-complete-replica-plan.md)。

需要支持 C++20 的编译器及 CMake 3.24 或更新版本。首次配置从上游获取固定版本并校验 SHA-256。关卡审计可独立构建，不依赖 SDL 或游戏素材。

```sh
cmake -S native -B build/native -DPVZ_ENABLE_DESKTOP=OFF
cmake --build build/native --config Release
ctest --test-dir build/native -C Release --output-on-failure
```

在 Windows Visual Studio 生成器下，从仓库根目录审计现有内容。

```powershell
./build/native/Release/PvZ2SHUTTLE.exe --audit-content ./content
```

只读检查 Android 备份的 RTON 版本、字节数及对象类（支持 Unicode 路径）：

```powershell
./build/native/Release/PvZ2SHUTTLE.exe --audit-android-save '<本地备份目录>/pp.dat'
```

此命令不输出个人字段值或改写原档。`migration_verified=false` 表示仅验证格式；尚未验证短字段含义和进度转换，不能据此导入或覆盖桌面进度。文件上限64MiB，损坏输入、非法UTF-8和冗余varint明确报错。

`--audit-levels` 输出可开局覆盖率与阻塞原因，用于确定下一批要实现的机制：

```powershell
./build/native/Release/PvZ2SHUTTLE.exe --audit-levels ./content
```

当前目录的 1,809 关中，1,802 关通过现有结构检查，并经审计实际构造、开战及推进一帧。该数值只表示初始化覆盖率，不表示完整玩法或复刻通过。砸罐子有 40 个布局覆盖层，Boss 有 69 个阶段/召唤覆盖层；生成过程中仍有删改和近似，详见审计。审计输出分为四态：`parsed` 1,809、`initializable` 1,802、`mechanism` 4、`compared` 0（轨道生成器收口后 `initializable` 为 **1,797**，见下）；另有 163 关的波次是重建的（`synthetic`）。入口表由 `tools/obb/entrypoints.py` 生成，把每个桌面关卡 id 绑到 OBB 文档槽（`aligned-slot` 摘要）与原包路径；`frontyard_1` 的归档路径是 `PACKAGES/LEVELS/YOURHOUSE1.RTON`，标题里的「Chapter 5」只是显示标签，其中 9 关为导入、1 关（`frontyard_67`）为重建。`mechanism` 由 `content/native/level_requirements.json` 的原始模块需求驱动：在解码器修正后（见 `docs/evidence/rton-semantics.md`），1,805 关声明了模块（共 118 类），只有 4 关的声明模块全部落在已实现集合里；先前 585 与 1,753 都是短名单推导出的高估值，已作废。`compared` 仍为 0 是因为还没有一关做过同版对照。轨道布局收口后，`initializable` 为 **1,797**：`railcart-layout` 由 8 降至 5（棋盘外轨道记入 `ignored`、`RailcarType` 被消费、多模块按索引合并），剩余 5 关的车都落在同列轨道段之外一行，`RowEnd=5` 的棋盘语义待取证，因此不截断也不扩格。Boss 的 `kongfu_51`（全库无 blade/kongfu 的 mech props）与 `mausoleum_40`（`ZombossRiftBattleModuleProperties`，另一种模块）仍阻塞。

显式阻塞的 7 关是 `frontyard_166`、`kongfu_51`、`mausoleum_40`，以及 4 个罐子内容多于网格的预设（`egypt_57`、`future_54`、`future_65`、`heian_28`，保留原始计数、等待网格语义取证）。

需要启动窗口时，使用 `-DPVZ_ENABLE_DESKTOP=ON` 配置独立构建目录。运行 `PvZ2SHUTTLE --launcher <本地素材目录>` 打开可缩放窗口，`--launcher-smoke` 解码、渲染一帧后退出。素材目录须含 `ui/launcher.png`。从旧版准备素材的方法见[构建与素材生成](../docs/BUILD.md)。

### 游玩前院第 1 关

```powershell
cmake -S native -B build/desktop -DPVZ_ENABLE_DESKTOP=ON
cmake --build build/desktop --config Release
./build/desktop/Release/PvZ2SHUTTLE.exe --play-first ./content
```

点击卡片选种子，按 Enter 开战。战斗中点击卡片或按 1–4 选卡，再点击草坪种植。点击阳光收集，X 选铲子，F 打开叶绿素模式后点击植物施用，空格暂停。结算后按 R 重开。画面使用程序绘制的图形，无需额外素材。

其它关卡用关卡 id 直接开局，选择界面标题会显示该关的世界与天数：

```powershell
./build/desktop/Release/PvZ2SHUTTLE.exe --play-level ./content cowboy_6
```

矿车按 `content/native/railcarts.json` 的出厂列与轨道行区间上下行驶（10 个布局中 7 个带 `approximate` 原因；`cowboy_12` 的 7 台车与 7 段轨道在解码器修正后完整保留，含列 0），按行碾压、到端折返、回位后等待五秒；载植物与玩家上下车仍未做。火炬树桩按 `fire_multiplier` 加倍豌豆伤害并发 `pea_ignited`；伞叶按 `blocks_lob` 拦下抛射并发 `lob_blocked`；其他 `support` 植物尚需独立行为。

Boss 关在草坪上直接摆出 Zomboss 与血条：它按 `content/native/bosses.json` 的阶段推进，受击到零血进入下一阶段，间隔按 `idle_min/idle_max` 抽取召唤动作，按权重放出该阶段的僵尸（`boss_spawned`/`boss_stage`/`boss_summoned`/`boss_defeated` 事件）。击败 Zomboss 即通关，不依赖波次计时。

前院首关按当前波剩余生命触发提前刷波，并显示旗帜波警告。携带叶绿素的僵尸显示 `F`，击败后点击绿色 `+1` 拾取。四种初始技能已有配置与内部测试：向日葵第 35、43、51 tick 各产 50 阳光，射手 60 颗 20 伤害弹体，坚果恢复本体并刷新 8000 护盾，土豆雷延迟复制、飞行一秒、落地后升起再武装。射手尚缺 PF_on 启动等待；源雷当前设定的第 92 tick 武装仍待 finish 回调取证，不能视为已核实。全部时序仍需同版对照。

导入 Python 存档后，通关写入独立的原生档位。默认目录由 SDL 选取，导入和游玩也可分别传入相同的目标文件路径。导入会保留原文件和其他进度字段，目标已经存在时会报错。新档位使用硬链接进行原子创建，手动指定位置时请使用支持硬链接的文件系统，例如 NTFS 或 APFS。

```powershell
./build/desktop/Release/PvZ2SHUTTLE.exe --import-save 'D:/path/to/Python/save.json'
```

### 固定输入回放

```powershell
./build/desktop/Release/PvZ2SHUTTLE.exe --replay-first ./content ./native/tests/first_replay.json > ./build/first-replay.jsonl
```

输入文件包含 `seed`、`ticks` 和按 `tick` 排序的 `actions`；可选的 `level` 字段指定关卡 id（缺省为 `frontyard_1`）。每 tick 对应 1/60 秒，同一 tick 可包含多次操作，输入在该时刻推进下一步前执行。可用操作为 `select`、`start`、`plant`、`shovel`、`collect_sun`、`collect_plantfood`、`apply_plantfood`、`break_vase`。草坪行列从 0 开始。输入无效或操作被拒绝时返回非零退出码。

JSONL 包含回放头、选卡、种植、阳光、波次计划与触发原因、伤害、叶绿素、推车和结算事件。保留输入脚本、JSONL、源码提交号及所用内容文件，即可重复比较该次原生战斗。运行 CTest 会在构建目录 `battle fixtures/replays/` 生成完整胜利和失败样本，再用命令行逐事件复验。

前院静态比对见 [APK 与 OBB 证据](../docs/superpowers/specs/2026-11-10-frontyard-apk-evidence.md)，全量关卡路径与地图入口见 [OBB 来源索引](../docs/obb-level-index.md)。完整的玩法、联网和发行验收见[原生重建设计](../docs/superpowers/specs/2026-11-10-native-client-design.md)。
