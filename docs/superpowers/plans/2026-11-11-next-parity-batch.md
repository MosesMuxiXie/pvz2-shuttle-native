# 第二轮审核后的下一批实施计划

> 第三轮后修订：原 Task 1/2 的选择与占位具体缺陷已修，连发/阵营/轨道示例/邻排伤害已有改进但仍有边界问题。最新执行顺序采用[第三轮后的计划](2026-11-11-post-third-audit-plan.md)，不重复实现已验证部分。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement task-by-task. 在当前会话直接实施，保留最后一次独立审阅；不重复执行已验证关闭的旧缺陷。

**Goal:** 关闭第二轮审核中的玩家输入、棋盘占位、错误战斗语义及不可信覆盖判定，使首关/代表模式具备可独立对照的基线。

**Architecture:** 沿用 C++20 / SDL3 / CMake。将卡片可选性、格子可放置性、弹体阵营及空间伤害各自集中为共享规则；数据转换保留原始身份和未支持状态，不再以近似布局通过完整支持验收。

**Tech Stack:** 现有 C++20、SDL3、CTest、JSON、Python 离线转换、Craft Anything / Ghidra。保持现有固定依赖版本。

**Spec:** [已批准设计](../specs/2026-11-10-native-client-design.md)、[完整计划](2026-11-11-complete-replica-plan.md)、[第二轮审核](../../audits/2026-11-11-native-reaudit.md)。

## 约束与验收重点

- HEAD `abcca37` 未变；本批从第二轮机器记录的工作区文件指纹开始。实施前检查差异，保留其他未提交工作。
- 上轮 F01/F02/F03/F11 的具体修复已验证，不重新实现。保留其回归测试。
- Windows 本地编译与回归；macOS Actions 生成 Universal 2 DMG，仅验证构建、架构、依赖、镜像和包内容，不启动应用。
- 现有 13/13、19/19 通过是保底，不是原版正确性标准。每个修复先增加能复现问题的失败用例，随后实现并跑相关回归。
- 完整对照依赖尚未补齐时，状态保持待核验。新近似项不能提高“原版机制完成”计数。

**Review Focus:** 动态奖励卡必须能走玩家输入；普通种植和复制使用相同占位；定时发射与碰撞分开；攻击阵营/范围对所有目标一致；含替代或原始依赖未知的数据不能被误判已还原。

## Task 1：奖励卡的真实玩家路径（R01）

**Files:** `native/src/battle.{hpp,cpp}`、`native/src/battle_screen.cpp`、`native/tests/mode_objective_test.cpp`；新增 `native/tests/battle_input_test.cpp`，在 `native/CMakeLists.txt` 注册。

**Interfaces:** `Battle::canSelectCard(int card) const` 统一回答卡片是否可供当前玩家选取。已选卡和有效免费奖励均可选，UI 与测试共用；选择卡片不消费奖励，成功落地后才消费。

- [x] 先复现 `frontyard_167`：不预选卡进入模式，打开 bonkchoy 罐，经与鼠标相同的选择入口持卡，点击空格落地；当前 selected=false 逻辑应失败。
- [x] 修正选择条件，覆盖已有卡奖励、新卡奖励、奖励用尽、暂停、失败放置与取消。
- [x] 添加 SDL 输入路径检查，至少实际执行点击卡片和点击草坪；不能只直接调用免费 `plant()` 来判通过。
- [x] 逻辑/桌面回归通过；更新 F04 状态并提交本项。

## Task 2：统一棋盘占位与复制规则（R07）

**Files:** `native/src/battle.{hpp,cpp}`、`native/tests/mode_objective_test.cpp`、`native/tests/plantfood_test.cpp`。

**Interfaces:** `Battle::isPlantCellAvailable(int row, int col) const` 仅检查棋盘对象/场地限制，不检查阳光、卡组或冷却；普通种植和复制候选查询复用它，飞行中的落点继续保留。

- [x] 失败用例：几乎满罐棋盘，源雷放在唯一合法空格，使用叶绿素后不能与罐子重叠；Boss 保留列不能生成复制雷。
- [x] 覆盖满格、只有一格、两个合法空格、同 tick 多次复制和飞行中再次种植；不满足两个落点时保留合法结果，不能覆盖或收取额外阳光。
- [x] 保持原版先选可用行再尝试区间的语义，空位查询改变不能重新引入按空格数量给行加权的问题。
- [x] 回放事件可追溯源雷和落点，完整回归后提交。

## Task 3：发射调度、弹体阵营和范围受击（R04、R05、R08）

**Files:** `native/src/battle.{hpp,cpp}`、`native/tests/behavior_test.cpp`、`native/tests/targeting_test.cpp`；新增 `native/tests/projectile_rules_test.cpp`。

**Interfaces:** `PendingShot` 保存到期 tick、来源、阵营、起点/方向及目标规则；`Shot` 明确来源阵营与弹体类型。统一范围查询用于普通僵尸和 Boss，保留目标自身免疫/可受击条件。

- [x] 写入三组失败用例：gatling 四发应按配置 6 tick 分隔；玩家卷心菜经过友方伞叶仍能命中；邻排樱桃与同形范围内 Boss 正常相交。
- [x] 每颗弹体从实际炮口产生，禁止用向后偏移模拟延迟。记录 `projectile_spawned` 事件以验证逐发 tick；覆盖来源死亡、暂停、重开和目标提前死亡。
- [x] 删除“友方卷心菜被伞叶挡掉才算正确”的断言；新增友方通过/敌方可拦/类型不匹配三类用例。伞叶范围、动画与时机后续按同版取证。
- [x] 范围伤害覆盖同排、邻排、刚好边界和范围外，Boss 与僵尸共用相交计算；按角色特殊免疫单独记录例外。
- [x] 运行全部回归并比较固定输入轨迹的预期变化；提交时说明规则变化。

## Task 4：轨道段匹配及真实矿车规格（R06 / F06）

**Files:** `tools/generate_railcarts.py`、`content/native/railcarts.json`、`native/src/catalog.{hpp,cpp}`、`native/src/battle.{hpp,cpp}`、`native/tests/behavior_test.cpp`；新增 `tools/obb/test_railcart_mapping.py`。

**Interfaces:** 一台车必须匹配同列且包含原始起始行的轨道段；无匹配/多重歧义产生结构化未支持原因，不能夹取到第一段。

- [x] 先加入 `cowboy_12` 列 5 双轨道用例：两车分别保持行 0/3，对应 [0,1]/[3,4]；不得变成 [0,1]。
- [x] 核对空/null 与数值 0 的原版语义，保留原始字段；7 个回退布局显式标记为近似，不因文件存在就算原版数据完整。
- [ ] 建立带植物的车体、玩家移动指令和轨道边界子规格，随后实现代表关；自动碾压不得继续作为原版矿车完成标准。
- [ ] 退出条件：本任务可以先交付正确数据映射，但 F06 只有在载植物、输入移动、受击/落点/死亡交互和同版对照通过后才关闭。

## Task 5：保留原始内容并纠正覆盖判定（R02、R03 / F05、F07、F08）

**Files:** `tools/generate_vase_layouts.py`、`tools/generate_boss_configs.py`、`tools/obb/level_packages.py`、`native/src/catalog.{hpp,cpp}`、`native/src/main.cpp`、`native/tests/level_support_test.cpp`；新增 `content/native/level_requirements.json` 与转换测试。

**Interfaces:** `level_requirements.json` 为每关保留原始包路径/校验值、实际模块需求、原始实体身份、未消费字段、替代/截断/合成状态。`mechanism` 只由这些需求及已验收实现共同决定，`compared` 仅由独立对照记录决定。

- [x] 失败用例：Boss 非召唤动作未支持、传送带需求未加载、罐子有 origin 替代、合成波未核实，均不得 mechanism=true。不能只验证 bool 计算公式与自身一致。（`level_requirements.json` + `mechanism` 1,753→585）
- [x] 消除对 contents 的静默切片：保留全部原始数组并报告 Count/网格冲突。四个截断样本改为显式阻塞（`egypt_57`/`future_54`/`future_65`/`heian_28`），可开局 1,806→1,802。
- [x] 对照原始名字建立实体，而不是增加更多 peashooter/basic 替身；临时近似可用于开发，但必须进入 unsupported 与报告。（罐子替身仍为替身，但已带 `origin` 并计入报告）
- [x] Boss 动作、波点换算、fall_time 等未实现字段进入需求/差异报告。`zomboss_battle` 只在有 boss 数据时算实现，其余动作仍列 unsupported。
- [x] 新审计输出逐关原因，保留初始化统计以兼容现有工具；1,753 已废弃，现为 585。离线索引与 C++ 审计用例全部通过。

## Task 6：技能时序与证据一致性（R09 / F13）

**Files:** `content/native/plantfood.json`、`native/src/battle.{hpp,cpp}`、`native/tests/plantfood_test.cpp`、`docs/evidence/plantfood-timing.md`；原始探针脚本/文本按哈希归档。

**Interfaces:** 分开记录 PAM 绝对帧号、片段播放时长、事件触发 tick、原生 finish 计时和实际配置值；每个结论附来源与证据状态。

- [ ] 提取豌豆射手自身 PF_on 资源和播放路径。**阻塞**：`PLANTBITPEASHOOTER_COMMON` block 796 为 RSB 字典 zstd（`FORMAT_ZSTD1_MAGICLESS` 报 Dictionary mismatch），字典未定位；出货 `delay_ticks` 仍为 0 且标注未验证。
- [ ] 测试直接加载出货配置验证启动等待及完整 60 发，另保留可配置延迟单元用例；不再仅靠测试内注入 30 来宣称已还原。
- [ ] 继续追踪公共 PF timer 与 finish 分派，明确源雷在 off 动画期间的状态。92/66 均未获得完整证据前维持待核验，不替换猜测。
- [ ] 校准向日葵片段实际时长与 use_special 偏移，保留 3×50 的已核实计数；原生证据与动态样本分别记录。
- [ ] 独立参考与 C++ 结果吻合后更新对应条目；静态帧表解出不能直接将整关 compared 设为 true。

## Task 7：可审阅提交与双平台验证

**Files:** 上述任务涉及文件、`native/CMakeLists.txt`、`.github/workflows/macos-dmg.yml`、审计/版本说明。

- [ ] 在每项修复的失败→通过证据齐全后按职责提交，避免混入其他未提交工作；最后进行一次独立审阅。
- [ ] 本地重新构建，逻辑/桌面/离线转换测试及完整胜负回放通过。新增玩家路径用例不能由 API 一致性用例替代。
- [ ] 把无未解决 P1 的具体提交送入既有 macOS Actions，等待完成并核对实际 headSha、Universal 2、镜像、包内容和 SHA-256；不测试应用启动。
- [ ] 绑定源码、数据、资源和证据版本，分别列出已完成样板、近似项和待取证项；不得把旧 DMG 当作当前修复验证。

## 完整复刻的后续门槛

本批通过后继续整体计划：首关玩法/画面/音频联合样板 → 原版资源播放器 → 场地与目标模块 → 专属角色/Boss/小游戏 → 原生菜单与长期进度 → 可用联网服务 → 全量验收及 Windows/macOS 发行。取证与网络只读发现可穿插进行。

尚需补齐的前置条件保持不变：可运行同版 APK 的参考环境或可追溯样本、Android 测试档、同版资源清单、逐项服务与测试身份。当前无可靠整体完成分母，不给完成百分比或无依据的完工日期。
