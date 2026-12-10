# 原生复刻进度审计（2026-11-11）

> 此为第一轮历史快照。其后已有修复；当前状态以[第二轮检测与审核](2026-11-11-native-reaudit.md)为准，不能继续把下文全部发现视为未修复。

## 结论

项目已有可构建的 C++20 / SDL3 原生原型、可回放的前院首关、内容索引和 macOS DMG 构建链路。工作区还加入了通用植物行为、叶绿素、矿车、砸罐子和 Boss 的基础实现，但这些扩展仍未提交，存在会影响正常游玩的缺陷及明显简化，不能记为完整复刻。

**1806 / 1809 是当前目录中能构造、开战并推进一帧的数量，不是高精度复刻完成率。** 本次没有取得任一完整关卡通过同版 APK 玩法、画面和音频联合对照的证据。没有可靠的完整功能分母，因此不报告整体完成百分比。

审计分开记录两个版本：已提交基线 `abcca37fde3fd06b01856779d43c65dc0885280c`，以及本次有未提交扩展的工作区。源码文件 SHA-256、计数、探针和索引摘要见[机器记录](2026-11-11-native-progress.json)。本文是检查结果；下面的缺陷尚未修复。

## 重新执行的检查

| 检查 | 结果 | 能证明的范围 |
| --- | --- | --- |
| `git archive HEAD` 到独立目录，再构建基线逻辑程序 | CTest 6/6 通过 | 已提交代码可从独立源码快照重建，首关、事件、回放及存档回归通过 |
| 当前工作区 `build/native` Release 构建 | CTest 10/10 通过 | 当前近似规则满足已有逻辑用例 |
| 当前工作区 `build/desktop` Release 构建 | CTest 15/15 通过 | 包含逻辑和 SDL dummy 单帧用例；不等于实际完整游玩 |
| `tools/obb/test_level_index.py` | unittest 6/6 通过 | 名称目录、包关联、别名歧义和未解析引用处理 |
| `--audit-content content` | 26 世界、1809 关、147 植物、55 僵尸 | 已有桌面目录规模；仍有 163 条合成规则，45 条砸罐子记录 |
| `--audit-levels content` | 1806 被分类可开局、3 阻塞 | 当前宽松支持检查的结果 |
| 对上述 1806 关逐个实际构造 `Battle`、开战、推进一帧 | 1806 成功，0 构造异常 | 补足了原有支持审计未实际构造关卡的缺口；没有执行全关胜负测试 |
| 结束条件反例：Boss 关清空普通波 | Boss 仍有 10000 HP、active=true、defeated=false，游戏已判胜 | 确认普通波结算绕过 Boss 目标 |
| 结束条件反例：砸罐子关清空普通波 | 仍有 20 个未打开罐子，游戏已判胜 | 确认砸罐子目标未接管结算 |
| 罐子奖励反例：`frontyard_167` | 成功释放 bonkchoy，但不存在对应可选卡片 | 确认奖励只记库存，无法完整进入玩家使用流程 |
| GitHub Actions 最近 macOS 构建 | run `42929528070` 成功，对应 `abcca37` | Universal 2、DMG、挂载和包内内容验证；不包含未提交扩展 |
| 本地已下载 DMG SHA-256 | 与作业生成的 `.sha256` 一致 | `ba2f91ee959089589a66419f5fae078dcd55c70b52f04ffc7be01f76d3ca51fb` |

macOS 按用户已确认范围不执行应用启动测试。最新成功[构建记录](https://github.com/MosesMuxiXie/pvz2-shuttle-pc/actions/runs/42929528070)不能作为当前未提交工作区通过 macOS 编译的证据。

本地复查产物：`build/native/progress-audit-{build,tests,head,probes-build}.log`、`build/desktop/progress-audit-{build,tests}.log`、`build/native/progress-audit-levels.json`、`build/native/progress-audit-probes.json`。探针源码和独立 CMake 项目在 `build/progress-audit-probes/`；独立基线源码和构建在 `build/progress-audit-head-src/` 与 `build/progress-audit-head/`。这些均为忽略的本地审计产物。

## 各部分真实状态

| 部分 | 已有成果 | 剩余缺口 / 状态 |
| --- | --- | --- |
| 原生底座 | C++20、CMake、SDL3、固定 60 tick、可注入随机种子、JSONL 事件、命令行回放、Unicode 路径 | 原生核心已建立；全部产品流程尚未从 Python 移植 |
| APK / OBB 取证 | Craft Anything、Ghidra、2116 包、1809 `LevelDefinition`、原始名称目录与包来源 | 原版模块和跨命名空间引用尚未全部闭合；Java/SDK 的实际玩家流程未验证 |
| 世界入口 | 1247 条关卡与 WorldData 完整键精确关联；1 条 WorldData 事件未关联 | 另外 562 关没有该类直接地图关联，可能属于模式/活动，不能据此判为缺失或已可达 |
| 首关 | 选卡、种植、阳光、刷波、旗帜、叶绿素掉落、推车、胜负、重开、存档及胜负回放 | 有参数和原生静态证据，缺完整同版 APK 对照；图像仍为程序占位 |
| 四种叶绿素 | 已有产阳光、60 发弹幕、8000 护盾、复制雷，具备输入及事件用例 | 射手缺已取证的 PF_on 等待；矿雷源雷第 92 帧武装未经最终回调链证明；选位概率也仍需按原版“先选行”核准 |
| 植物 | 147 条注册记录、11 类通用行为都有基础代码 | 类别覆盖不等于逐植物覆盖；连发、三行、减速、特殊增益、等级和多数叶绿素技能等未实现 |
| 僵尸 | 55 条注册记录，基础移动/啃食/生命与合并护甲 | 53 条 walk、1 条 gargantuar、1 条 jump 注册类型未转化为完整专属状态机；本体/护甲独立规则待补 |
| 矿车 | 有自动碾压并重置的实体与内部测试 | 与原始 Railcart 的载植物、轨道列和竖直行程规则不符，需重做 |
| 砸罐子 | 44 个布局覆盖层，破罐、僵尸和种子库存基础实现 | 39/44 布局含卡组外奖励；56 个原始植物名被跳过，收集物被丢弃，未知僵尸可能替换；模式路由、结算和 UI 未闭合 |
| Boss | 69 个配置覆盖层、阶段血量、简单召唤、受击与胜利事件 | 非召唤动作被过滤，若干属性未消费；身份回退、随机位置和波点换算为近似，伤害入口不完整 |
| 界面与表现 | PNG 启动窗口、程序绘制战斗、基本输入 | 世界图、菜单、图鉴、商店、花园、融合、设置、点歌机等原生产品流程未接通；原版动画、字体、音效和音乐播放器未接通 |
| 存档 | Python v2/v3 字段保留导入、原子创建、首关胜利幂等与并发导入测试 | 仍仅正确记录首关；世界解锁、奖励、消费、成长、Android 档案兼容和通用进度待做 |
| 联网 | 设计中有服务清单；2026-11-10 有公开网站/版本接口访问证据 | 当前 C++ 没有完整网络适配层；登录、云档、活动、资源下发均不能记为已接入或不可接入 |
| Windows 发行 | MSVC 原生程序可编译；已有旧版 Inno Setup 文件 | 旧发行脚本基于旧目录，尚无经过验收的当前原生安装包/便携包 |
| macOS 发行 | GitHub Actions Universal 2 开发 DMG 成功 | 最新开发包只含已提交基线；未签名、未公证；最终包需绑定最终源码、数据和资源版本 |

索引摘要还报告模块引用 resolved=14811、missing=106、ambiguous=19、unindexed_scope=1。一般引用 unindexed_scope=145698 是尚未展开的命名空间引用次数，**不能直接解释为缺失资源数量**。静态本地机制定义数量也不能直接作为运行时启用关卡数。[索引说明](../obb-level-index.md)

目前仅被宽松审计阻塞的三关为 `frontyard_166`、`kongfu_51`、`mausoleum_40`。这不表示其余关卡没有规则缺口。

## 审阅发现与处理顺序

P1 表示阻止把当前扩展作为完整可玩版本交付；P2 表示应在对应功能验收前修复。下列问题均未在本次审计中修改运行时代码。

| 编号 | 级别 | 证据位置 | 问题、玩家影响与必要处理 |
| --- | --- | --- | --- |
| F01 | P1 | [battle_screen.cpp](../../native/src/battle_screen.cpp:117)、[battle.hpp](../../native/src/battle.hpp:23) | 11 类植物仍索引仅 4 项的颜色和名称数组。新增行为植物种下后可发生越界读取/崩溃。补类型完整覆盖并让渲染测试实际种下每种行为 |
| F02 | P1 | [battle_screen.cpp](../../native/src/battle_screen.cpp:270)、[save.cpp](../../native/src/save.cpp:140) | 任意关卡胜利仍调用硬编码 `frontyard:0` 的写档入口，真实关卡没有记录通关。改为传递实际关卡身份，测试多世界和重复通关 |
| F03 | P1 | [battle.cpp](../../native/src/battle.cpp:638) | 普通波耗尽直接判胜，不检查 Boss 或未开罐；砸罐模式仍跑合成普通波。两个最小反例已实际复现。目标、波次和奖励必须由模式接管 |
| F04 | P1 | [battle.cpp](../../native/src/battle.cpp:194)、[battle.cpp](../../native/src/battle.cpp:434)、[battle_screen.cpp](../../native/src/battle_screen.cpp:287) | 罐子只增加 freeSeeds，卡片仅来自原卡组；39/44 布局存在不可用奖励。UI 还要求种子预先选中。补动态奖励卡和完整选择/种植流程 |
| F05 | P1 | [catalog.cpp](../../native/src/catalog.cpp:340)、[level_support_test.cpp](../../native/tests/level_support_test.cpp:65) | 支持检查忽略传送带、潮汐、保护目标、元素及原版模块，只看粗略结构。分开统计可解析、可初始化、机制实现、原版对照，不再把覆盖层存在当作模式完成 |
| F06 | P1 | [battle.cpp](../../native/src/battle.cpp:1126)、[原始 Railcart 字段](../evidence/rton-findings.md:243) | 矿车实际为自动水平碾压器，原始列坐标/轨道行范围未实现。重建带植物的轨道载体和玩家移动输入 |
| F07 | P1 | [generate_vase_layouts.py](../../tools/generate_vase_layouts.py:57)、[布局报告](../evidence/vase-layouts.md) | 未知僵尸回退、缺失植物和收集物被删除。例如 beach_70 30 格只生成 19 罐。保留原始身份及缺失依赖，完整模式验收不得静默删改 |
| F08 | P1 | [generate_boss_configs.py](../../tools/generate_boss_configs.py:100)、[battle.cpp](../../native/src/battle.cpp:964) | Boss 丢弃非召唤攻击，波点除 400 估算数量（注释写 150），spawn_delay/fall_time 未加载，stun/reserved 未消费。按动作类实现并显式报告不支持项 |
| F09 | P1 | [battle.cpp](../../native/src/battle.cpp:771)、[battle.cpp](../../native/src/battle.cpp:925) | 普通射击忽略连发/三行/减速字段；所有 support 都按火炬处理，僵尸专属状态缺失。改为逐身份能力组合和可追溯行为测试 |
| F10 | P2 | [battle.cpp](../../native/src/battle.cpp:941) | 只有普通直射路径伤害 Boss；投射、爆破、喷雾等不能参与预期战术。统一可受击目标与伤害入口 |
| F11 | P2 | [battle.cpp](../../native/src/battle.cpp:429)、[battle.cpp](../../native/src/battle.cpp:567)、[battle.cpp](../../native/src/battle.cpp:1026) | 前置/后置递增混用会使波次与召唤僵尸 ID 重复，影响投射锁定和回旋命中去重。统一唯一 ID 分配 |
| F12 | P2 | [battle.cpp](../../native/src/battle.cpp:390)、[battle.cpp](../../native/src/battle.cpp:422) | 未开罐不占用种植检查格，种上植物后又阻止破罐；复制雷也可能覆盖。统一棋盘占位与飞行落点预留 |
| F13 | P2 | `plantfood.json`, `battle.cpp` | 射手 PF_on 等待、矿雷结束边界 | 已修：`delay_ticks` 覆盖 PF_on 等待；PAM 帧表确认土豆雷 `use_action` 在 `plantfood_on+43`、`plantfood_off` 播完下一帧为 `+92`，向日葵 `use_special` 为 `+36/+44/+52`（引擎按 −1 命中 35/43/51）；见 `docs/evidence/plantfood-timing.md` |

叶绿素取证可恢复的本地证据在 `D:/Temp/User/pvz-shuttle-apk-parity/`：`pf-ability-sun-count.txt`、`pf-ability-pea-mine-animation.txt`、`pf-ability-range.txt`、`pf-ability-clone-landing.txt`、`pf-custom-vtablepatch.txt`、`pf-custom-sun-output.txt`、`pf-pam-timing.json`。向日葵已纠正为计数器限定的 **3×50**，不能用两轮动画乘成 6×50。源雷 66/92 帧的最终结论尚未取得，不能把任何一方写成已证实值。

## 原有工作的验证边界

- API 生成输入和事件，再用同一模拟器 CLI 重放，能检查一致性；若模拟器两处使用同一个错误规则，两者仍会通过。必须另存来自原版或独立已核实规则的参考样本。
- 现有单帧用例通常只种第 0 张卡，未覆盖新增行为的显示。Boss 用例简化了血量和召唤，砸罐用例直接调用种植 API，均没有覆盖真实玩家完整流程。
- 原有 OBB 分析存在阶段性旧结论，例如“纯美术/音频”以及 `BTRT` 魔数；后续 RTON 文档已推翻/纠正。引用时优先采用原始字节、校验值、最新解析结果，并保留修订记录。
- 当前主机无可用 ADB，`VirtualizationFirmwareEnabled=False`。静态逆向可继续，但同版 APK 的动态对照仍需参考设备、可运行 ARM64 环境或带操作记录的同版样本。

下一步按[完整复刻实施计划](../superpowers/plans/2026-11-11-complete-replica-plan.md)推进，首先关闭 F01–F05，再校正证据和首关样板，随后按机制逐批扩展。

## 第一批修复记录（2026-11-11 下午）

| 编号 | 状态 | 处理与证据 |
| --- | --- | --- |
| F01 | 已修 | `plantStyle(Battle::PlantKind)` 覆盖全部十一类行为，绘制不再按四类数组取色；卡组超过四张时种子条自动两行。新增 `plant_render_smoke`（`native/tests/plant_render_smoke.cmake`）种下十一类植物并留存对照帧，卡组刻意不以向日葵开头。 |
| F02 | 已修 | 新增 `recordBattleWin(path, world, oneBasedLevelIndex)`，仍写 `world:zeroBasedIndex` 键，`recordFirstBattleWin` 保留为首关包装；界面改传 `level.world`/`level.index`。新增 `level_progress`：跨世界键、重复通关幂等、导入保留未知字段、发布失败退出、并发写档。 |
| F03 | 已修 | 波次清空不再直接判胜：在场 Zomboss 与未开启罐子都会阻止结算；砸罐关清空占位波次，模式只由罐子驱动。新增 `mode_objectives` 的 Boss 与罐子两条反例。 |
| F04 | 已修（普通植物） | 开罐后若卡组没有该植物，补建种子卡并发 `card_added`；免费种子不扣阳光、不需预先选中。叶绿素收集物仍未建模，留给 F07。 |
| F12 | 部分修复 | 未开启的罐子现在占用种植格；飞行落点预留与复制雷覆盖仍未处理，等待 F10/F11 的目标身份重构。 |
| F10 | 已修 | Boss 统一经 `bossWithin(row, low, high)` 受击：直射、抛射、回旋镖、爆破、喷雾五条路径都调用 `damageBoss`；`boss_damaged` 带 `kind:"boss"` 与 `id`。`targeting` 的 `boss_reach` 用例确认四种来源都命中（lob 5 / boomerang 11 / fume 7 / instant 1）。 |
| F11 | 已修 | `nextZombieId_` 从 1 起统一自增，波次/罐子/Boss 召唤共用同一空间；`zombie_damaged` 增加 `kind:"zombie"`、`type` 与 `id`。`targeting` 的 `identity` 用例断言 Boss、波次与罐子僵尸的 id 互不相同，且事件都指名目标。 |
| F05 | 部分修复 | `LevelSupport` 增加 `modules`/`unsupported`/`synthetic` 与四态（`parsed`/`initializable`/`mechanism`/`compared`）；`--audit-levels` 输出四态计数、合成关（163）与模块覆盖。当前：parsed 1809、initializable 1806、mechanism 1753、compared 0；railcart 10 与 special 45 明确标为近似。传送带/潮汐/保护目标等模块尚未从 RTON 导入，属阶段 A。 |
| F13 | 部分修复 | 射手新增 `delay_ticks`（PF_on 等待，缺省 0）并由 `starter_plantfood` 新用例覆盖；取证状态写入 `docs/evidence/plantfood-timing.md`（逐条标注探针来源或假设）。矿雷 92 帧仍为假设，PAM 事件块未解码前不再改动。 |
| F06 | 已修（轨道与列） | `tools/generate_railcarts.py` 从 `RailcartProperties` 生成 `content/native/railcarts.json`（10 关，7 关回退）；`Catalog::railcarts` 载入，矿车按出厂列与轨道行区间上下行驶、按行碾压、到端折返并回位。载植物尚未实现，`railcart` 模块仍标近似。 |
| F07 | 已修 | `tools/generate_vase_layouts.py` 重写：缺植物按 behavior 选替身（`stand_ins=186`）、僵尸按名前缀最长匹配、收集物保留为 `collect`（`plantfood`/`sun`）并带 `origin`；`Vase` 增 `collect`/`origin`，破罐发阳光或叶绿素并发 `vase_broken`。 |
| F08 | 已修（时序与保留列） | 召唤按 `spawn_delay` 入队、`flushPendingSummons` 到期落地并带 `fall_time`；`reserved_columns` 禁止种植；阶段推进后等待 `idle_min + stun_time`。非召唤动作仍未消费，留待阶段 F。 |
| F09 | 已修 | `Card` 增 `lanes/shots/burstInterval/pierce/slowFactor/fireMultiplier/blocksLob`，射手按 `rows` 多行齐射、按 `extra.shots` 连发、减速命中写 `zombie_slowed` 并由移动逻辑消费、穿透弹保留、火炬仅按 `fire_multiplier` 加倍、伞叶拦下抛射并发 `lob_blocked`；`seed_behaviors` 增四组用例。 |
| F13（尾） | 未完成（证据阻塞） | 92 帧需 PAM 事件块解码确认；本轮尝试按 `docs/evidence/obb/pf-pam-decoder-reference.rs` 复写解码器（`adds`/`moves` 字段序）在 `pf-obb-1659/1928/4227-data.bin` 上仍在帧命令处越界，说明 `MoveFlags` 位序未对齐。下一步以 `libczProject.so` 中的 `ZOMBIE_WALK` 等 PAM 解码器常量反推位序，再取 `POTATOMINE` 植物养料的 `use_action`/`finish` 帧号。 |

本次改动对应的测试口径：逻辑 12/12、桌面 18/18（`plant_render_smoke`、`level_progress`、`mode_objectives` 为新增）。这些仍是内部测试，不等于同版对照。

## 阶段 A 起点（2026-11-11 晚）

- 已新增 `tools/obb/level_packages.py`：把 `composite-shell.bin` 解码出的 2,116 篇 RTON 文档逐篇记录偏移、长度与 SHA-256，并把 1,809 个 `content/levels/*.json` 按 `extra.package` 关联到文档序号。实测 `documents=2116 levels=1809 missing=0 mismatched=0`，报告写入 `docs/evidence/level-packages.md`，机器可读表在 `build/obb-index/level-packages.json`。
- 这一步只完成「身份可核验」，尚未把模块需求（传送带/潮汐/保护目标/元素等）逐关展开；下一项是把每关的 `Modules`、`StageModule` 与 `WaveManagerProps` 字段摘要写进同一张表，供 F05 的四态改用真实模块清单判定。

