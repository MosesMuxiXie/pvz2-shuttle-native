# SHUTTLE Reimagined 主计划

以 Windows 本地策略游戏为交付目标。保留现有战斗、选关、经济和存档入口，用原创角色绘制、温室主题和更清晰的视觉层级统一玩家体验。参考原版实拍中的卡片可读性、交互路径和角色占格比例。

## 本轮交付

1. 完成当前图鉴全量覆盖。所有缺少专属立绘或可渲染骨骼的条目，通过原创绘制程序按条目生成独立轮廓和图集。逐条校验 RGBA、裁切范围、透明边界和轮廓唯一性。
2. 重做主菜单和商店。主界面明确区分继续、地图和功能入口，商店用可点击的卡片货架和详情面板。统一间距、行高、货币数字对齐和长文本截断规则。
3. 放大战斗角色并保持脚点稳定。骨骼取基准姿势的可见轮廓，原创贴图按透明边界适配格子。分别校验近景植物、敌人、装甲、矿车和六行棋盘。
4. 按独立项验收。全量图鉴检查、主菜单与商店实拍、首关与高密度战斗截图、现有 Windows 测试和引擎回归。存档与数值语义继续沿用当前实现。

## 本轮实测

- 图鉴 167 个植物条目和 428 个敌人条目均有可用画面。557 个条目使用逐条绘制的 Reimagined 插画，33 个使用骨骼渲染，5 个使用已有专属双姿势立绘。
- 15 页新图集收录 924 张插画，同时覆盖图鉴、战斗变体与商店种子包。已校验透明边界、像素与剪影。
- 主菜单、商店、图鉴、地图、选关与设置采用统一的温室配色。商店支持从鼠标完成分类、翻页、选择、领取和返回。
- 埃及关卡检查首排装甲敌人与顶栏，海盗关卡检查窄格内的植物，海岸六行矿车关检查末排和轨道。点击和拖卡使用与绘制相同的棋盘坐标。
- Windows Release 测试 57 项、引擎回归 32 项、稳定截图 14 项通过。诊断日志和实际游戏截图在工作区的 build/reimagined 目录。试玩版为 build/desktop-gate/Release/PvZ2SHUTTLE.exe，使用本地资源目录。

## 2026-12-01 界面更新

- 以模拟器截图中的倒角、下沉槽、厚边按钮和纸色详情为参考，绘制温室主题的木框、铜缘和釉面。主菜单、商店、图鉴、地图、选关、设置、花园、每日挑战、成就、公告和战斗控件共用这套材质。
- 图鉴中部每页陈列 12 张肖像卡，左右分别保留大幅预览与纸色详情。鼠标可选卡和翻页。
- 主菜单与商店按钮支持悬停高光、压下位移和松开确认。设置音量可拖动，静音、帧率和战斗速度保留键盘入口并支持鼠标。
- 验收截图写入工作区的 build/reimagined-depth/screens，旧版截图仍可在 build/reimagined/screens 对照。

## 2026-12-01 机制验收

- 战斗接通布防后开战、隐形敌人、死亡爆炸、元素反应和指定敌人空投。芦荟可以治疗前方相邻植物，磁力菇可以移除近处敌人的金属护甲，甜菜可以攻击周围敌人。图鉴升级会改变实际战斗数值。
- 11 个三消关卡从正常入口开启原创「花芽回路」。键鼠均可操作。通关写入章节进度，原战斗附加星目标仍待制定对应的谜题条件。
- 温室商店采用本地金币、宝石和薄荷币结算。596 个商品中有 496 个具备支付和交付规则，新增道具、碎片、嫩芽和徽章为本地设计。花园可浇水、施肥、用蜜蜂授粉，战斗获得的嫩芽可用于快速种植。养护收获能为下一次种植对应植物提供叶绿素。
- 成就页可本地核验 25 项，日常可参与 14 项，加入每日签到、轮换精选和三关周章节。设置可以按世界和战斗阶段筛选并试听 47 首本地曲目。
- 关卡台账仍登记 12 类变体缺少独立玩法，涉及 134 关。首领的 34 类动作中有 20 类仍缺对应实现。未接入项目还包括服务器活动、安卓存档迁移，以及部分角色的专属动作与音效。

## 独立玩法与首领动作

- 巡灯急令、釉片接力、折线弹廊和风标测距采用独立棋盘，合计从 26 关进入。通关写入主线存档。多标签关优先应用街机规则，街机目前只结算通关星。
- 另外八类接入战场。潮汐关能排水，列阵接力需要布成两列，轨道运送要求载着植物抵达终点，限时擂台按有效击败计分。警戒防守、体型变体、星灯阵和育苗场都有各自的战斗规则。
- 34 类首领动作都接入运行时，包含蓄力、目标格、打断、伤害、召唤、位移和持久障碍。首领按关卡包匹配，恢复四个旧版无法识别的出场点。70 个首领标签关能出场，海盗 41 关按砸罐优先处理。美术依据现有可用动作选择，缺少对应动画时使用通用过渡。
- 关卡台账中 20 类玩法均有可运行规则。另有 254 关涉及夜战、风力或通用变体表，仍需独立核验。

## 后续

1. 优先为序章常用植物与敌人补画专属动作，再逐个扩展到各世界的主要角色。
2. 用同样的原创场景风格补足世界和活动的美术差异，按关卡入口、战斗、结算做整条路径回归。
3. 收到试玩反馈后，优先调整遮挡、节奏、文字密度与可操作性，并把确认后的画面加入截图基线。

以下保留此前的调查记录，供追溯原有数据和功能。

---

## 历史调查与旧计划（2026-11-30）

> 生成时间：2026-11-30，依据 `master = 8b80da0`（P0/P1 视觉审计轮之后）。
> 只写**实测**数字；每条都给出复现命令或产物路径。与 `docs/PROGRESS.md`（现状快照）、
> `docs/COMPLETENESS.md`（缺陷台账 C1–C65）配合看。
> 本文件是**待做事的计划**，不是完成度报告；已经做完的条目只作为「不要再排期」的排除项列出。

## 0. 一句话

能玩、能通关、有声、有存档、双击即玩，数据对齐 460.9；**剩下的缺口集中在三块**：
①「玩法种类」——20 种小游戏里只有 4 种有本体；②「内容名册」——僵尸 1127 只有 111 行、support 族 34 株空实现；
③「美术解码」——fmt150 那 156 个图集只有轮廓没有颜色。工程侧只剩存档目录策略与门禁抗抖。

## 1. 判据与红线（每个任务都适用）

1. **只写实测**：交付里出现的数字必须能从命令或产物复现；推断标「推断」。
2. **不许编数据**：拿不到就写 `unknowns` + 原因（`mechanic_entity_resolution.json`、`plant_art_gaps.json` 是模板）。
3. **门禁**：改完必须 `pwsh -File tools/check_all.ps1 -AllowMatrixChange -UpdateLedger` → `EXIT=0`
   且 `audit / python / desktop` 三行 ledger 一致；`[inconclusive]` 不算通过。
4. **写作用域**：`native/src/main.cpp`、`native/CMakeLists.txt` 由队长统一改；单任务不得同时改两个屏的渲染文件。
5. **回归**：动了画面就要重锚 `tools/snapshot_baseline.py`（12 场景），动了战斗内核就要跑 `tools/smoke_rebaseline.py --check`（32 场景）。
6. **占位原则**：解不出的美术就画全透明/虚线框并**在 UI 上说明**，不许用噪点或灰板充数（C65 的做法）。

## 2. 现状快照（先看这一节，避免重复排期）

| 维度 | 数字 | 来源 |
| --- | --- | --- |
| 关卡 | 1809 关 / 26 世界 | `content/levels/*.json` |
| 关卡机制 | 25 kind，18 有读取点；`withUnknown()` 293 关 | `level_mechanics.json` 的 `counts` |
| 可玩性口径 | playable 1340 / 仅数据 454 / 小游戏 16 / 引擎可跑 1225（**注意见 §3 R0-1**） | `level_playability.json` 的 `counts` |
| 小游戏 | 20 kind / 813 关；**本体只有 4 种**（vasebreaker 47、rail 196、conveyor 332、protecttheplant 197） | `minigames.json` + `level_playability.json` 的 `minigameEngineGapsByKind` |
| 未实现小游戏关数 | 247 关（laststand 73 / tide 77 / deathexplosion 17 / bowling 15 / beghouled 11 / cowboy 10 / cannon 8 / column 8 / invisighoul 8 / bigtrouble 6 / joust 4 / seeingstars 3 / bonuschallenge 2 / camel 2 / sproutplanting 2 / whackazombie 1） | 同上 |
| 植物名册 | 409 行（手工 147 + pack 262）；可玩 304 / 阻断 35（缺成本 23、缺美术 15、两者 3） | `--content-report`、`plant_playable.json` |
| 僵尸名册 | **111 行**，波次实际引用 47 条；pack 侧 1127 | `content/zombies.json`、`playability` 的 `mechanicsByKind` |
| 掉落 | 575 行：315 落地 / 123 显式不落地 | `rewards_from_pack.json` 的 `counts.byKind` |
| 商店 | 585 行：可买 478 / 不可买 107（not implemented 58、seed_pack 24、setting 16、sun_shovel 3、seed_slots 2、sun_start_bonus 2、collectible 1、mower_charges 1） | `shop_unlock.json`、t119 报告 |
| 美术 | base 1135 / 提取 1134；**240 个 base 页面有噪点**（fmt150 156 / fmt147 82 / fmt160 2），其中 158 个已换全透明占位 | `--art-audit` 原文、C65 |
| 图鉴立绘 | 植物 164/167、僵尸 256/428 | t113 报告 |
| 音频 | 65/65 可解码；抽查非空音效引用加别名后 554/751 匹配 | 用户审计 + `--audio-audit` |
| 门禁 | audit 40 / python 1020 / desktop 57 | `check_all.ps1` 末段 |

## 3. 阶段与任务

规模口径：**S** ≤ 半天，**M** 1–2 天，**L** 3 天以上（按「一个人、有测试、过门禁」估）。

### R0 对账（先做，否则后面的优先级是错的）

| id | 任务 | 为什么 | 交付 | 验收 | 规模 |
| --- | --- | --- | --- | --- | --- |
| R0-1 | **把可玩性判据与内核实际读取点对齐** | `level_playability.py` 的 `MECHANISMS` 里 `events.tide/frost/strength`、`mutators`、`boardGrid` 仍是 `wired: False`，但内核已有读取点（`mechanics.cpp:380/417` 事件排期、`:476` mutators、`:435` boardGrid）。于是「引擎可跑 1225」被低估，P0 清单也在重复排已经做完的事 | 改 `tools/contentc/level_playability.py` 的注册表（wired=True + 引用行号；boardGrid 若只搬不阻断就单列 `carried`），重算 `level_playability.json` | `--check` 幂等；`blockersByKind` 里 `boardGrid/mutators/events.*` 消失；`counts.playable` 与 `levelsWithEngineGap` 更新；`docs` 三处数字同步；≥8 例测试（含「注册表必须覆盖 `kCovered`」） | S |
| R0-2 | **spider / night 两条的定性写死** | spider 118 关的实体已证存在（23 个 imp id 命中 `pkg_2115`），night 187 关**没有** `NightModule`（夜晚信号是「不挂 DefaultSunDropper」）。两者若继续挂在 `wired: False`，会一直污染「不可玩」计数 | 注册表里给两条写 `note` + `probe` 字段，说明「缺的是实体落地 / 缺的是视觉与阳光规则」 | 报告段落 + 注册表注释；`unknowns` 计数不增 | S |

### R1 玩法本体（决定「像不像原版」的大头）

| id | 任务 | 为什么 | 交付 | 验收 | 规模 |
| --- | --- | --- | --- | --- | --- |
| R1-1 | **laststand（坚不可摧，73 关）** | 未实现小游戏里关数最多的一类；参数齐（StartingSun 72/73、waveCount 73/73） | `native/src/engine/laststand.{hpp,cpp}`：无天降阳光、固定种子槽、波次清空即胜；`WorldOptions::laststand`；`--run-level` 出 `laststand:{waves,planted,sunFromSky:0}` | 抽 5 关跑满 3 波不崩；`ctest -R laststand` ≥8 段；反向探针 2 条（给阳光/漏波次判定必须红）；`mechanics` 与 `playability` 的 minigame 缺口减 73 | M |
| R1-2 | **beghouled（宝石迷阵，11 关）** | 三消是独立棋盘逻辑，不碰战斗内核即可做；`matchesToWin` 11/11 齐 | `engine/beghouled.{hpp,cpp}`：棋盘、交换、三连判定、胜负；`--minigame beghouled <level>` 无头回执 | 11 关初始化不抛；≥8 段；探针「不消除也必须赢」必须红 | M |
| R1-3 | **spider 空投 imp 落地（118 关）** | 实体已证存在，缺的是把 `SpiderZombieName + SpiderCount` 变成 spawner 池；现在 `world.cpp:1120-1122` pool 为空、计数进 `mechanicUnknown_` | `mechanics.cpp` 读两个字段 → `SpawnerSpec`；`world.cpp` 出怪 | `chinesegarden_*` 的 `--run-level` 出 `spiderSpawned>0`；`level_mechanics.json` 的 spider 类从 unknown 移出；≥6 段 + 2 探针 | M |
| R1-4 | **其余 13 kind 的可行性底账** | 剩下 174 关分散在 13 种玩法里（tide 77、deathexplosion 17、bowling 15、cowboy 10、cannon 8、column 8、invisighoul 8、bigtrouble 6、joust 4、seeingstars 3、bonuschallenge 2、camel 2、sproutplanting 2、whackazombie 1）；先知道每种缺什么能力，再决定做不做 | `native/generated/minigame_plan.json`：每 kind 的 levels、参数覆盖率、所需引擎能力、可复用模块、可行性判定 | 13 kind × 26 世界集合自洽；≥10 例；不写玩法、不估工期以外的数；报告一节 | S–M |

### R2 内容名册（决定「敌人和植物够不够」）

| id | 任务 | 为什么 | 交付 | 验收 | 规模 |
| --- | --- | --- | --- | --- | --- |
| R2-1 | **僵尸名册 111 → 覆盖波次引用** | pack 侧 1127 条，客户端 111 行；波次实际引用 47 条已能跑，但「引用不到的」没有行，任何按 id 的查表都会 miss | `tools/contentc/zombie_roster.py` 扩到「波次/生成器/小游戏引用到的全部 id」；`zombie_roster.json` 扩字段；`--content-report zombies=N` | 每个波次引用都能解析（0 unresolved）；authored 55 行零改动；`--check` 幂等；≥12 例 | M–L |
| R2-2 | **`support` 族 34 株空实现（C11）** | `native/src/engine/registry.cpp:347-349` 只有 `own()`，34 株 support 植物等于没效果 | aura 层：邻格加成/护盾/减速，按 content 的 family 字段驱动 | 34 株每株有可观测效果（`--run-level` 计数或快照）；≥6 段；探针「aura 关掉后数值必须变」 | M |

### R3 经济闭环

| id | 任务 | 为什么 | 交付 | 验收 | 规模 |
| --- | --- | --- | --- | --- | --- |
| R3-1 | **掉落 123 行拆成「能落地 / 不能落地」两堆** | 现在只写 `reward_unmodelled{kind}`；trophy 18 / pinata 18 / xp 14 / note 11 / collectable 9 / gem 6 / powerup 6 / none 5 / upgrade 3 / star 1 / giftbox 1 / coin 30 | 能落地的进 `Progress`（xp、gem 已有字段；coin 30 行缺关卡坐标 → 需按 `levelOrRange` 反解）；不能落地的写 `native/generated/reward_blocked.json` + 原因 | 可落地行数上升、`unlanded` 下降且两数相加守恒；保存字节仅在非空时变化；≥8 例 | M |
| R3-2 | **商店 107 行不可买的收口** | 58 行 "not implemented" 里多数是 seed_pack/setting 两类 payload；改完可买还能再涨 | `shop.cpp` payload 白名单扩 seed_pack（发种子）、setting（写存档开关）；UI 原因同步 | 可买 478 → ≥520（按实际可落地计）；每行仍有中文原因；≥6 例 + 反向探针 | M |

### R4 美术与表现

| id | 任务 | 为什么 | 交付 | 验收 | 规模 |
| --- | --- | --- | --- | --- | --- |
| R4-1 | **fmt150 颜色（C65，156 base）** | 现在 156 个图集全透明：火龙草、割草机、部分植物立绘都是空白。这是「像不像原版」最刺眼的一处 | 继续攻 8 字节 colour 段；已知否证：块排列×9、selector 两种、半字节序、双半互换、强制 individual、按 1 B/texel 与 4 B/texel、半尺寸 RGBA8 | 硬判据：割草机钢灰机身 + 深色轮子、向日葵黄瓣绿茎、火龙草橙红火焰；`--art-audit` 的 `noisy pages` 从 240 降；`battle-pirate_1` 重锚 | L（不确定） |
| R4-2 | **图鉴僵尸立绘 256/428 → 428** | 172 只僵尸没有立绘，图鉴里是虚线框 | 按 `zombie_roster` 的 id 补 `art` 键（同 t115 的两级匹配），补不到的进 gaps | 覆盖率 > 400/428；无花括号、无内部 id；≥6 例 | M |
| R4-3 | **动作帧验收（攻击/受击/死亡 + 音效）** | 用户点名要「按主线出场顺序验收攻击、受击、死亡和对应音效」；现在立绘只取第一帧 | `tools/contentc/anim_frames.py` 抽每株 3 个动作帧 + 绑音效；`docs/media/` 出对照图 | 主线前 20 株逐株有 3 帧 + 音效名；抽帧失败进 gaps；≥8 例 | M |

### R5 工程与发布

| id | 任务 | 为什么 | 交付 | 验收 | 规模 |
| --- | --- | --- | --- | --- | --- |
| R5-1 | **存档目录策略（S7 最后一格）** | 现在必须显式 `--progress`，双击启动把档写在工作目录 | 默认 `%LOCALAPPDATA%\PvZ2SHUTTLE\save.json`；`--progress` 覆盖；旧档迁移（version + 只增不减策略写死）；README/安装包说明 | 无参数启动能写能读；迁移三种旧档（0 字节/半截/旧 version）各给回执；≥6 例 | S–M |
| R5-2 | **`RlConfig` / `ThymedEventSchedule` 消费者（C57）** | 460.9 新数据有 17 字段 + 30 条活动（445 关引用），现在零消费者 | Thymed：日历层 + 每日挑战池（复用 `daily`）；RlConfig：明确「不反推」或做只读展示 | Thymed 至少「今天该开哪几个活动」可算（`--events --date`）；RlConfig 二选一有书面结论 | M |
| R5-3 | **门禁抗抖（C44）** | 并行编辑时仍会 `[inconclusive]`；已改成内容哈希打戳，但 ledger 仍可能被判不一致 | 开跑前拍树指纹、结束比对；对 `native/generated` 幂等重写做白名单 | 两个并行任务同时改不同文件时，门禁仍能给 `EXIT=0`（或明确指出是谁动的手） | S |
| R5-4 | **全量安装包重出** | 上一版 `-Full` 包是 6.35 GiB / 9,847 条目（`79ef4668…`），那之后新增了主循环、世界场景、12 场景基线 | `tools/package.ps1 -Full` 重跑 + 四条零环境变量冒烟 | zip sha256 记录在 `PARITY_BASELINE.md`；`--version` / `--menu` / `--run-level` / `--shop-screen` / `--news` 全 exit 0 | S |

## 4. 优先级矩阵与建议排期

| 优先级 | 任务 | 理由 |
| --- | --- | --- |
| **必须先做** | R0-1、R0-2 | 判据过期会让后面所有排期重复劳动 |
| **第一冲刺（1 周）** | R1-1、R1-2、R1-3 | 一次性把「可玩」从 1340 推到 ~1650（laststand 73 + beghouled 11 + spider 118 解阻） |
| **第二冲刺（1 周）** | R3-1、R3-2、R2-2、R4-2 | 经济与名册的「能感知到的完成度」提升最快 |
| **第三冲刺（持续）** | R4-1 | 唯一的大不确定性；成功即美术从 82% 跳到 ~95% |
| **随时可塞** | R1-4、R5-1、R5-2、R5-3、R5-4 | 小、独立、不与别人抢文件 |

预期口径变化（做完前两冲刺）：

- `level_playability.counts.playable`：1340 → **≥1640**（R0-1 修正 + R1-1/R1-2 的 84 关 + R1-3 的 118 关）；
- `minigameEngineGapsByKind`：16 项 247 关 → **剩余 ≤163 关 / 14 项**（laststand 与 beghouled 清零）；
- 商店可买：478 → **≥520**；掉落落地：315 → **≥340**；
- 僵尸行：111 → **覆盖全部波次引用**（预期 ~200+，以 R2-1 实测为准）。

## 5. 明确不做（写下来避免反复讨论）

- **元素反应运行时**：数据零元素字段，只有可选 `authored` 层且默认关。
- **核心库 460.11 的肉鸽 / 老虎机 / 酸性 / 虚空龙**：460.9 数据 0 命中，不反推（C59）。
- **mint / star 货币的真实来源**：原版服务端下发；本地只展示与免费领取。
- **联网对战 / 账号 / 排行榜**：S9 范围，按用户要求本轮已改成本地化。
- **原版世界地图的路径与节点坐标**：数据里没有，卡片网格就是当前的诚实形态。

## 6. 已知坑（下一个人会踩）

1. **`cmake` 不在 PATH**：`C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\`。
2. **宿主 `HTTP_PROXY/http_proxy` 大小写重复**会让 CL.exe 报 `MSB6001`：先 `Remove-Item Env:http_proxy` 等。
3. **多配置生成器**的 ctest 必须带 `-C Release`，否则全是 Not Run。
4. **陈旧对象**：改了头文件但只重建部分 target 时会出「同一符号既 UNDEF 又 DEF」，删对应 `.obj` 与 `.lib` 重建。
5. **PowerShell 里 `python -c`** 带反引号/中文引号会被吃掉 → 写 UTF-8 `.py` 落盘再跑。
6. **OneDrive 会改 mtime**：任何拿 mtime 当判据的检查都会误报（门禁已改内容哈希）。
7. **并行改同一文件**必然冲突：`main.cpp` / `CMakeLists.txt` / `battle_view.cpp` 三个热点由一人串行改。

## 7. 每个任务收尾时的固定动作

```powershell
# 1) 单测与目标测试
ctest -C Release -R "<名字>"
# 2) 画面回归（动了渲染才需要）
python tools\snapshot_baseline.py --check --exe C:\pvzbuild\<tree>\Release\PvZ2SHUTTLE.exe
# 3) 战斗内核回归（动了引擎才需要）
python tools\smoke_rebaseline.py --check --exe C:\pvzbuild\<tree>\Release\PvZ2SHUTTLE.exe
# 4) 门禁（静树）
pwsh -File tools\check_all.ps1 -AllowMatrixChange -UpdateLedger
```

文档同步：`docs/COMPLETENESS.md`（新缺陷编号）、`docs/PROGRESS.md`（表格数字）、`docs/PARITY_BASELINE.md`（基线变更）。
