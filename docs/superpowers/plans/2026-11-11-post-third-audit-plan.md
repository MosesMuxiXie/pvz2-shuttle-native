# 第三轮审核后的实施计划

> 后续数据核对已发现影响基础配置的解析与哈希错误。新执行顺序以[数据可信度恢复计划](2026-11-11-data-fidelity-recovery.md)为先；本文的稳定性、队列生命周期与范围伤害任务仍需验证，并未自动关闭。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement task-by-task. 沿用当前会话直接实施及最后一次独立审阅的方式；本文件替代上一批计划尚未实施的排列顺序。

**Goal:** 获得可重复验证的原生基线，关闭本轮发现的排队攻击和区域伤害边界，再推进可信的首关同版样板。

**Architecture:** 保留 C++20 / SDL3 / CMake 架构。写档失败先取得诊断；植物与排队行为通过实例身份关联；攻击区域独立于目标类型；原版模块和转换差异决定覆盖状态。离线工具继续使用 Python，运行时不引入 Python。

**Tech Stack:** 现有 C++20、SDL3、CTest、MSVC、Python 离线工具、Craft Anything、Ghidra、GitHub Actions / CPack。

**Spec:** [批准的设计](../specs/2026-11-10-native-client-design.md)、[完整计划](2026-11-11-complete-replica-plan.md)、[第三轮审核](../../audits/2026-11-11-native-third-audit.md)。

## 全局约束

- 从第三轮 42 个文件指纹及 HEAD `abcca37` 开始检查差异，保存未提交工作；不能把分支 HEAD 当作当前已审核修复版本。
- 原版固定 26.10.1 / versionCode 460；基础库、SHUTTLE 补丁、OBB、PAM 和动态样本分别保存出处。静态帧表不能替代原生状态回调。
- Windows 10/11 x64。macOS 11+ Universal 2 DMG 由 Actions 构建和检查架构/依赖/镜像/内容，不执行应用启动。
- 本轮首次逻辑结果为 13/14，后续 5 次单项通过不能覆盖该失败。诊断之前不盲改超时或重试，也不取消并发测试。
- 已验证的 R01/R07、代表轨道绑段、分时连发、友方通过和邻排樱桃不重新实现；新增用例补齐它们的边界。
- 初始化、内部规则测试、SDL 输入、同版对照、平台发行各自记录，不以机制计数 1753 宣称已完成复刻。

## Review Focus

1. 工作线程异常、同目录重复测试、文件暂时锁定：失败必须报告原因并保留有效存档；由 Task 1 的诊断/故障注入覆盖。
2. 发射中铲除、死亡、同格重种、重开：未发射动作不可脱离来源继续执行；由 Task 2 生命周期用例覆盖。
3. 整行与面积攻击打 Boss/普通僵尸：相同区域规则和边界一致；由 Task 3 正负空间用例覆盖。
4. 动态卡片经坐标转换、暂停、取消和落地：完整玩家事件路径不能只靠 helper/API；由 Task 4 SDL 事件驱动覆盖。
5. 原始引用未知、转换截断或替代、回退轨道、未消费 Boss 动作：不得误判机制已还原；由 Task 5 转换与覆盖用例覆盖。

## Task 1：定位间歇失败并恢复可重复验证（T01，优先）

**Files:** `native/tests/progress_test.cpp`、`native/src/save.cpp`、`native/CMakeLists.txt`；必要时新增 `native/tests/save_failure_test.cpp`，诊断输出保存在独立构建目录。

**Interfaces:** 工作线程将 `std::exception_ptr` 回传主线程；所有线程已 join 后再重新抛出。文件失败诊断携带阶段、路径、线程/尝试编号和系统错误码；保留现有成功/失败语义。

- [ ] 保存首次失败日志、源码快照和独立重跑结果；首先确认没有两个进程同时清理/写入同一测试夹具目录。
- [ ] 在测试副本或诊断构建中捕获工作线程异常，必要时采集进程转储；第二线程创建失败也不能使可 join 的第一线程在析构时终止进程。
- [ ] 加入可控写档失败用例，确认测试明确返回失败并保留路径/错误，而非静默成功或无诊断 fail-fast。
- [ ] 用取得的证据区分测试隔离问题、Windows 文件锁、资源错误或实际程序缺陷；再给对应修复添加失败→通过用例。不得先猜一个根因。
- [ ] 原因已解释后，运行独立目录中的完整逻辑/桌面套件及约定的重复并发场景；无诊断的间歇失败未处理前不完成本项。若尚未复现，交付诊断能力但保持 T01 开放。

## Task 2：排队发射绑定来源实例（T02）

**Files:** `native/src/battle.{hpp,cpp}`、`native/tests/behavior_test.cpp`、`native/tests/targeting_test.cpp`；新增 `native/tests/attack_lifecycle_test.cpp` 并注册。

**Interfaces:** `Plant` 获得稳定实例 ID；`PendingShot` 保存该 `sourceId`。到期发射必须验证原实例仍存活且允许执行该动作；已生成 `Shot` 与尚未发射动作分别管理。

- [ ] 失败用例：gatling tick2 首发后铲除；tick8/14/20 不能再出现新 projectile_spawned，已经在飞的首发不被清除。
- [ ] 覆盖来源被僵尸杀死、同格种入新实例、暂停恢复、退出重开；新实例不能继承旧队列。
- [ ] 保留未中断的四发及 6 tick 间隔；普通单发、三行与技能发射回归通过。
- [ ] 源状态切换/技能中断规则在取得原版证据后明确，不能把位置相同当作实例相同。
- [ ] 固定输入回放一致，通过审阅后提交本项。

## Task 3：统一攻击区域与 Boss 碰撞（T03）

**Files:** `native/src/battle.{hpp,cpp}`、`native/tests/targeting_test.cpp`、`native/tests/behavior_test.cpp`。

**Interfaces:** 明确表达整行区域和矩形面积区域，目标相交函数消费同一几何描述。若 Boss 碰撞盒覆盖多排，其形状须来自已核实数据，不能用全部五行容差代替。

- [ ] 失败用例：jalapeno 在 row0，Boss/普通僵尸在 row3；两种目标按同一区域规则结算，不得只跨排伤害 Boss。
- [ ] 保留同排整行命中、邻排樱桃命中；补范围外、刚好边界、Boss 不活动/已击败的负例。
- [ ] 拆开 `rowWide` 与 `rowSlack` 推导，避免修正面积攻击时扩张整行攻击。
- [ ] 对比伤害事件顺序、数量与 HP，运行全部目标和胜负回放后提交。

## Task 4：补完整 SDL 玩家路径与敌方抛射规格

**Files:** `native/src/battle_screen.cpp`、`native/src/battle.{hpp,cpp}`、`native/tests/battle_input_test.cpp`、`native/CMakeLists.txt`；新增 `native/tests/reward_event_smoke.cmake`。

**Interfaces:** 测试向与正常窗口相同的事件处理入口发送鼠标/键盘事件；坐标转换、持卡、取消与放置共同经过实际玩家路径。helper 测试继续作为单元层保留。

- [ ] 通过事件执行开罐、点击动态奖励卡、点击草坪落地，覆盖逻辑视口缩放、暂停、非法格、取消后重新选择和奖励用尽。
- [ ] 不再把直接调用 pickCard/plant 的 smoke 描述为完整 SDL 事件验收；报告明确区分两者。
- [ ] 对敌方抛射另写原版子规格：来源、阵营、目标植物、落地伤害、伞叶范围与触发时刻。当前只有友方 lob 创建器，不能以友方通过测试宣布敌方拦截完成。
- [ ] 在相应敌方攻击被实现并取得独立参考后，验证友方通过/敌方拦截/范围外落地三类结果；否则保持敌方部分开放。

## Task 5：关闭不可信覆盖与有损转换（R02、R03，承接旧计划）

**Files:** `tools/generate_vase_layouts.py`、`tools/generate_boss_configs.py`、`tools/generate_railcarts.py`、`tools/obb/level_packages.py`、`native/src/catalog.{hpp,cpp}`、`native/src/main.cpp`；新增转换回归与 `content/native/level_requirements.json`。

**Interfaces:** 每关需求包含原始包/模块/演员身份、未解析引用、未消费动作及合成/替代/截断/回退标记。只有所有必需能力有已验收实现才可进入 mechanism；对照结果独立登记。

- [ ] 先写失败用例：含未实现 Boss 动作、传送带需求、origin 行为替代、合成波或未知引用的关卡不能标为机制完整。
- [ ] 对四处罐内容截断保留完整原始数据，核对 Count、排除格及生成语义，冲突明确报告；不能静默切片或随意扩格。
- [ ] 轨道未匹配/多段歧义不得悄悄夹取到最近段；7 个回退布局维持近似状态，待取得真实字段后替换。
- [ ] `fall_time`、非召唤 Boss 攻击、波点预算及演员身份仍未实现的部分进入报告，不以日志记账当作行为完成。
- [ ] 全量输出可追踪的逐关阻塞原因，保留初始化统计。旧 1753 不能作为新的验收基准。

## Task 6：技能原生证据闭合与首关独立参考（R09）

**Files:** `content/native/plantfood.json`、`native/src/battle.{hpp,cpp}`、`native/tests/plantfood_test.cpp`、`docs/evidence/plantfood-timing.md`；新增按哈希归档的参考事件/画面样本目录。

**Interfaces:** 分开记录绝对 PAM 帧号、片段实际时长、原生计时/finish 分派、配置值和动态观察；测试加载实际 sidecar 验证已核实值。

- [ ] 提取豌豆射手自身 PF_on 与原生等待路径，确认精确延迟后写入出货配置；测试内注入 30 只能证明参数机制。
- [ ] 追踪源雷回调，确认 92 是否包含视觉 off 段。没有证据时维持开放，不能将 66 或 92 作为已证实结论。
- [ ] 校准向日葵的片段切换与整体事件偏移，保留已核实的 3×50 总量；继续区分静态取证和原版动态样本。
- [ ] 取得首关的独立事件和关键画面/声音参考，覆盖四种技能、刷波、暂停、胜负和奖励。由同一模拟器生成的 API/CLI 轨迹只作为一致性回归。

## Task 7：可审阅版本与双平台产物

**Files:** 本批相关源码、测试、证据、版本说明及 `.github/workflows/macos-dmg.yml`。

- [ ] 依职责提交已验收修改，最后执行一次独立代码审阅；不要把其他未提交工作混入修复提交。
- [ ] T01 的验证稳定性与本批 P1 未关闭前不发布当前扩展；保留失败历史，不以最近一次成功覆盖审计记录。
- [ ] 对确定提交重新运行 Windows 逻辑、桌面输入和回放测试，再通过 Actions 检查 macOS Universal 2、依赖、镜像、包内容与校验和；无需启动应用。
- [ ] 产物明确绑定源码/数据/资源/证据版本和已知差异。旧 abcca37 DMG 不充当本批验证。

## 后续完整复刻

本批通过后，继续[整体计划](2026-11-11-complete-replica-plan.md)：同版首关样板 → 原版资源/动画/音频 → 通用场地与目标 → 专属角色、Boss 和特殊模式 → 菜单、世界图与长期进度 → 可接入联网服务 → 全量验收与 Windows/macOS 发行。

联网只读发现、资源清单和静态引用闭合可在等待参考设备时推进。完整动态对照仍需要可运行 26.10.1 的环境或可追溯样本、对应测试档和必要服务测试身份。没有完整需求分母和代表场景实测之前，不报告整体完成百分比或无依据的完工日期。
