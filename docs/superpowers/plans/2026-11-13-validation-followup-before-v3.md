# 再审核后的剩余修复与样板准入实施计划

> **历史快照：第三轮计划修订前版本。** 包含已撤回的SunValue原字段假设；当前按[现行八项计划](2026-11-13-validation-followup.md)及[第三轮审核](../../audits/2026-11-13-native-verification-3.md)执行，不把下文历史当前标记当最新状态。

> **当前执行版本：2026-11-13第二轮验证。** 以[新实测报告](../../audits/2026-11-13-native-verification-2.md)和各Task下的“第二轮后剩余”执行；旧RED步骤保留合同，不代表要重新实现已通过部分。原生26/26、桌面33/33、工具56+12，机制/对照仍0。本轮只审核规划，未实施剩余修复。

| Task | 已独立验证 | 仍需执行 |
| --- | --- | --- |
| 1 | 同一启动器的第二创建失败能join | worker/准备复制异常收拢、同步起点与主动取消 |
| 2 | 合法payload/slot/path矛盾及重复需求拒绝 | 缺entries降级、source.file子块绑定 |
| 3 | handler/tag/activation/status边界 | 实际原字段映射与运行消费证据 |
| 4 | 引用对、共享scope、resolved原值 | OBB/入口验证、malformed原值与entry定位 |
| 5 | 固定预算与总节点累计 | 真正合法正例、派生串/缓存、分配前检查 |
| 6 | z=3.9近目标及身后Boss | 半径边缘首次接触，z=4.1负例 |
| 7 | 全默认目标编译配置及元数据 | 含修复提交的真实Actions运行，不启动 |
| 8 | 受控失败诊断 | 实际存档间歇失败根因仍open |

当前优先先修Task5的预算正例/漏计费与Task1的worker异常，再按2/3/4/6推进；独立项可调序。Mac配置不再重复实现，存档实际故障证据缺少时不猜修复。CHANGELOG.md:9既有尾空白已在本轮文档清理，保留首次失败日志并复查diff。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans。沿用用户选定的当前会话直接实施。本文是已有设计的后续修订；本轮只审核与规划，下面未勾选项尚未实现。

**Goal:** 补齐上一批部分修复留下的真实调用路径和证据门槛，然后恢复首个同版样板的取证与实现。

**Architecture:** 保留现有 C++20 / SDL3 / CMake 与 PackageGraph。让输入来源、真实处理器与字段消费共同约束能力声明；让测试故障注入经过实际调用点。审计摘要、运行时机制与 APK 对照分别验收。

**Tech Stack:** 现有 C++ / CTest / Python 离线工具、MSVC、AppleClang、GitHub Actions、ADB/Craft/Ghidra、ProcDump/CDB；无新增发行运行时依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81 工作包执行图](2026-11-12-complete-replica-execution-map.md)、[本轮验证](../../audits/2026-11-13-native-reaudit.md)、[上一批七项任务合同](2026-11-12-post-handoff-audit-plan.md)。

## Global Constraints

- Windows 10/11 x64；macOS 11+ Universal2 DMG 由 Actions 构建，只编译/结构检查，**不运行 Mac CTest 或应用**。
- 保留未提交树、首次失败、原包和私人档案；不 reset/clean，不整体 stage，不公开私人导出。
- 已批准原生重建与联网全范围不变；不重新选引擎。原版服务仅在核实不可接入后标注。
- 基线 26/26、33/33、54+12 与 6 个语义用例通过，不代替新负例。成熟度 1809/1797/0/0，mechanism/compared 不靠 JSON 声明升级。
- 先运行新用例观察失败，再修真实路径、运行适用回归、独立审核。沿用上一批有效修复，不能为新用例修改掉旧回归预期。
- 每个任务交接记录来源摘要、命令/退出码、RED→GREEN、适用范围与未决证据；提交只包含该任务审阅过的源码/元数据，不包含原包、私人档、dump。

## Review Focus

1. 仅第一线程启动后创建失败：Task1 必须经过 progress 使用的同一启动器，不复制协议。
2. 格式合法但摘要/路径/长度矛盾、来源缺失：Task2 逐字段真实文件负例。
3. 不存在 handler、未消费字段、缺 activation：Task3 不能单凭 status 升级机制。
4. 解码引用对、共享文档同名动作、未知复合值：Task4 以原始输入形态测试并验证来源。
5. padding 改预算、跨容器总值、同帧不同类别目标：Task5/6 在受控内存和几何范围检验。

## 第一轮验收状态（历史；当前以顶部和Task剩余项为准）

| 旧 Task | 本轮裁定 | 新任务 |
| --- | --- | --- |
| 1 平台/线程 | 便携编译已过，调用点与实际 Mac 门槛未过 | 1、7 |
| 2 来源 | package/release/document 等已补，完整交叉字段与缺表门槛未过 | 2 |
| 3 波次 | duplicate/标量类型改善，激活链/跨文档/无损/来源仍缺 | 4 |
| 4 能力 | 辅助标签统一查询有效，真实处理器绑定未过 | 3 |
| 5 Boss | 身后误命中已修，同帧近目标优先未过 | 6 |
| 6 RTON | 小放大例已拒绝，固定总预算未过 | 5 |
| 7 存档 | 诊断增强，真实根因仍开放 | 8 |

默认顺序 1→2→3→4→5→6→7；独立任务可调序。Task8 需实际失败证据，无法复现时保留 open，并继续独立工作。单个样板只依赖所选切片，不等待全部 2070 边或 1743 身份。

### Task 1: 在实际并发调用点实现线程启动取消

**第二轮后剩余：** `worker_exception_returns_diagnostic` 必须让runtime_error任务正常返回ok=false、诊断包含原错误、其他任务取消并join，不能进程异常退出。增加 `task_copy_failure_after_first_start`，使准备复制也位于异常安全范围。progress并发用例恢复可取消的共同起点；取消测试断言被主动唤醒，不能靠2秒超时满足5秒上限。第二factory失败的现有有效路径只保留回归。

**主任务/发现：** P02.1 / B01。**前置：** 无。

**Files:** 修改 `native/tests/progress_test.cpp`、`thread_start_test.cpp`；新增 `native/tests/support/thread_group.hpp` 作为唯一测试启动协议；修改 `native/CMakeLists.txt` 仅在需要时加入目标/超时。

**Interfaces:** 沿用当前 `ConcurrentRunResult { bool ok; std::string diagnostic; }`、`ConcurrentTask = std::function<void(const std::atomic<bool>&)>`、`ThreadFactory = std::function<std::thread(std::function<void()>)>`、`runConcurrent(std::span<const ConcurrentTask> tasks, const ThreadFactory& factory=defaultThreadFactory) -> ConcurrentRunResult`。同步返回，创建/准备复制/worker异常均收拢已启动线程。恢复helper拥有的共同起点，gate状态受同一mutex保护；取消主动唤醒该gate，正常开门需全部预期worker就绪。task自行配合取消，不承诺强行中断任意阻塞系统调用。progress与thread_start共用，生产存档代码不依赖测试辅助。

- [ ] RED：`second_creation_failure_joins_first` 在第一 worker 确认进入等待后，第二次 factory 抛 system_error；子进程不得触发 terminate、不得超时，返回错误、第一线程退出且已 join。复用实际 progress 入口验证，不只检查新 Group。
- [ ] RED：首线程失败、正常双线程、worker 异常、取消先于 wait、失败诊断保留；不要用未捕获的 worker 异常终止整个测试。删去无锁写 gate.open。
- [ ] 最小实现同一取消/等待/清理协议；保留 16 次不同关卡并发胜利与未知字段保留。
- [ ] Run：`ctest --test-dir build/native -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`，再适用全套。Expected：新故障注入由 RED→GREEN，退出码不再为审计捕获的 86；无悬挂。
- [ ] 审阅差异并形成独立提交；未证实历史 failfast 原因时继续保留原记录。

### Task 2: 补齐来源字段与 mechanism 的来源前置

**第二轮后剩余：** 四类合法字段矛盾和重复requirement已通过，不重做。新增 `missing_entry_blocks_mechanism_with_implemented_only_requirement`；另用真实文件加载分别篡改source.file.length、file.sha256或移除file子块。若为旧格式允许降级，必须显式缺可信来源、不得mechanism=true；在来源合同齐全时须与entry/payload/file范围及摘要绑定。补全夹具自身id/key。

**主任务/发现：** P03.3/P03.5 / B02。**前置：** 现有表可直接使用。

**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/{entrypoint_trust,requirement_trust,entrypoints}_test.cpp`。

**Interfaces:** `LevelRequirement` 保留 `source.file.path`、文件范围/摘要；`loadCatalog` 对 entry/requirement/level 一致字段全比较（document/package/release、offset、slot/payload 长度和摘要、archive path）。`inspectLevelSupport` 对缺失可信 entry 添加明确 unsupported 原因；来源存在不等于实际入口已被 APK 验收。

- [ ] RED：有效单关分别改合法 payload digest、payload_length=1、slot_length+4096、另一合法 `.RTON` 路径、重复 requirement ID；每次明确拒绝且错误点名字段与关卡。保留旧无效格式用例。
- [ ] RED：真实 implemented seed_bank 的最小需求（declaredCount=1、无 unresolved）有来源时通过来源门槛；缺 entry 或来源表时 mechanism=false，不能靠其他未实现模块让断言偶然通过。
- [ ] 修正 night-probe 等夹具自身 id 与 map key，避免读取另一个关卡的需求；规范降级加载的诊断。
- [ ] Run：`ctest --test-dir build/native -C Release -R 'entrypoint|requirement|catalog|level_support' --output-on-failure`；重核 1809 条实际 slot/payload/archive 及全部 CTest。Expected：负例拒绝、真实来源零差异、成熟度不凭修校验上升。
- [ ] 记录并独立提交，不重新生成无变化的全部表。

### Task 3: 让能力声明绑定真实 C++ 消费路径

**第二轮后剩余：** 新注册表保留；增加 `source_sun_value_changes_sky_event`，从可信原模块参数经实际导入/归一化路径改变SunValue，验证天空阳光事件数值随之变化，不能直接塞原字段到extra假定其接口。记录每关所需字段、转换、消费与未处理状态；原模块未消费字段阻止mechanism。当前固定25与白名单声明不能构成该证据；必要时先下调sun_dropper/seed_bank声明。

**主任务/发现：** P03.5 / B03。**前置：** Task2 的来源门槛。

**Files:** `native/src/catalog.*`；新增 `native/src/module_contracts.{hpp,cpp}`；`native/tests/module_contracts_test.cpp`、`native/src/main.cpp`、`native/CMakeLists.txt`，必要时更新 `tools/obb/module_contracts.py`。

**Interfaces:** C++ 注册表提供规范 tag、真实 handler 标识、允许的 activation 与已消费字段集合；`loadCapabilities`/`inspectLevelSupport` 中 JSON 声明不能高于注册表和具体关卡字段的实际消费能力。辅助 tag 使用显式映射；尚无运行路径的标签保持 data_only/partial/unimplemented。CLI 将 data_only 单列。

- [ ] RED：NoSuchHandler、空/未知 activation、缺字段、源字段未消费、未知 tag、partial/data_only 冒充；本轮 night 假 handler 例必须不再 mechanism=true。
- [ ] 增加有效注册/已消费字段的正例与辅助 tag 缺合同回归。不能只硬编码允许的五个字符串或让“注册”与模拟逻辑脱节。
- [ ] 最小实现注册/消费绑定；对当前五个 implemented 声明逐项给出真实消费证据，必要时下调，而不是补虚假 handler 通过测试。
- [ ] Run：module_contracts、level_support、逐关审计与全套；115 类摘要四类之和=115，聚合一致。Expected：任何元数据谎报不能升级机制，原版 compared 仍需独立证据。
- [ ] 独立审阅与提交该合同边界。

### Task 4: 修波次引用对、共享 scope、原值和来源拒绝

**第二轮后剩余：** `forged_entries_rejected_with_correct_blob_decoder` 同时固定真实blob/decoder，再变入口document/path/offset/hash；必须在写出前拒绝。直接绑定read_packages返回的解压流/目录与slot，不能把可选环境摘要当唯一来源。`same_wave_entry_pointers_are_unique` 要求包含entry序号；`malformed_entry_preserves_full_json` 保存长对象完整原值及keep=0。引用对、共享文档、resolved raw_objdata已有效，只保留回归。

**主任务/发现：** P03.1/P03.4/P05.4 / B04。**前置：** PackageGraph；来源引用 Task2。

**Files:** `tools/obb/wave_layouts.py`、`test_wave_layouts.py`；如有公共遍历缺口则 `package_graph.py`；核验后才更新 `content/native/waves.json`、`docs/evidence/wave-plans.md`。

**Interfaces:** `walk(node,pointer)` 先识别整个 `[scope,alias]` / RTID 引用，再递归容器；每条边使用其拥有者 document。行动引用使用 manager.document，pointer 包括 wave 和 entry 序号。保留原始 objdata 或 raw 字段及来源 pointer，typed 摘要作为附加字段。来源校验输入 OBB 解压流、目录、blob、decoder 和 entrypoint 摘要，任何错配停止生成。

- [ ] RED：Level.Modules→Link.Next 引用对→manager；本地/共享链及循环真正经过该路径；共享 manager 文档 1 与本关同名 Spawn（Delay1/999）必须选择文档 1。
- [ ] RED：Row 为 object/list、Weight=0、自定义复合字段、未知动作、malformed entry 均能回溯原值，不能用 None/repr 截断代替；仍保留 ambiguous40 类负例。
- [ ] RED：交换 blob、篡改入口 document/path/digest/offset、不同 decoder 身份，必须在输出前失败；不要靠 summary 打印摘要。
- [ ] 修正后先生成到新的 build 审计目录，与正式文件逐项解释差异。本轮内存诊断的 1709/100 仅是排障结果，不硬编码为最终正确数。独立解释全部 1708 个分类变化及 shared 动作变化。
- [ ] Run：`python -m unittest discover -s tools/obb -p 'test_*.py'`；`python tools/obb/compare_rton.py --report build/<本次>/python-rton.json`；临时重生成两遍，字节一致且摘要匹配。Expected：引用目标/源字段有可追溯证明，无首项选择或 scope 兜底。
- [ ] 审阅后替换正式证据 sidecar 并独立提交；未有运行时合同前 wave_manager 继续 data_only。

### Task 5: 实现固定、可注入的全局 RTON 限额

**第二轮后剩余：** 所有成功断言直接调用decodeRton并核对值/类型；删除用!refuses推导成功的写法。修复隐式根对象内错误对象/整数键夹具，总节点明确含根。新增 `empty_rtid_charged`（键x预算2不够值）、`named_rtid_charged`、`cache_initial_result_copy_charged`；缓存与JSON保留副本都收费，派生串计算长度后先扣预算再构造。rawText及array.reserve前检查字符串/剩余总节点，注入小额度验证，无OOM试验。固定64MiB内的2.1MB高压缩比文档默认应可解；padding不得改变相同额度的判定。

**主任务/发现：** P10.3/P10.4 输入基础 / B05。**前置：** 保持现有真实 corpus 语义。

**Files:** `native/src/rton.{hpp,cpp}`、`native/tests/{rton,rton_budget}_test.cpp`、Android 格式审计；文档 `native/README.md`。

**Interfaces:** 新增 `RtonLimits`，默认 file/span 64MiB、depth256、单容器100万、总 value 节点100万、字符串/键/缓存与派生串总预算64MiB。`decodeRton(span, limits={})`、`readRtonFile(path, limits={})` 保留默认调用兼容。新总限额是工程约束，不是原版格式常量；检查发生在 reserve/构造/复制前，溢出安全且不依赖 DONE 后 padding。可注入小限额供测试。

- [ ] RED：两个子数组合计超过可注入总节点；跨容器累计串/键/缓存初建及召回/RTID 派生串超限；分配前拒绝，错误有偏移和预算名称。
- [ ] RED：相同 payload 增加合法 padding 不改变节点/展开预算判定；输入大小超限包含 decodeRton span 入口。小于限额的同形例必须通过。
- [ ] 修正 8×政策：移除其作为格式限制的地位；不要在每个容器重置预算。保留原先放大样本，按明确注入限额断言，而不是默认把所有高压缩比文档认定恶意。
- [ ] Run：RTON/Android 格式回归；逐 slot 导出 2116 文档，与独立解码器比较；3 份私人样本格式及值/类型比较且原 SHA 不变。Expected：0 语义差异；负例稳定拒绝，不靠 OOM。
- [ ] 记录上限与实际最大用量、独立审阅并提交。

### Task 6: 在目标类别间选择最早碰撞

**第二轮后剩余：** 新增 `zombie_radius_contact_before_boss`：shot3.9→4.0167，z.x4.1、半径0.22，Boss.x4.5、半宽0.5，必须先伤僵尸20、Boss不变；再测交换远近及起点重叠。候选统一返回线段与区间的首次交点/参数，起点已重叠取0；不能以僵尸中心对比Boss边缘。保留现有Contact等距规则、z=3.9及身后回归。

**主任务/发现：** P02.3/P05.2/P09.2 / B06。**前置：** 保留已通过的身后 Boss 回归。

**Files:** `native/src/battle.cpp`、`native/tests/targeting_test.cpp`，如确有职责需要则新增小型碰撞辅助文件。

**Interfaces:** 使用同一 tick 的有向线段，比较所有可命中候选的首次接触位置；普通单体弹先命中最近候选，不先按 Boss 类别分支。pierce/阵营/排/struck 继续明确处理；不以此声称原版形状已校准。

- [ ] RED：Boss x4.5、普通僵尸 x3.9、shot x3.9，damage20 的受控例要求 zombie HP99980/Boss100000；交换远近应反转，跨排与身后均不能误伤。
- [ ] 增加等距稳定选择、跨帧跨越、pierce、普通/PF 及铲除后飞行弹体的适用正例。先从正常可复现事件建立夹具；必要受控状态写入放测试辅助，不修改生产 const API 只为测试。
- [ ] 实现最早碰撞选择，不破坏原身后 0 命中。
- [ ] Run：`ctest --test-dir build/native -C Release -R 'targeting|attack_lifecycle|row_attack_bounds|replay' --output-on-failure`，再全套。Expected：两类候选按几何顺序，已有回放无未解释变化。
- [ ] 独立审阅并提交。

### Task 7: Mac 全部测试目标的真实编译门槛

**第二轮后剩余：** 工作流全部默认目标配置和元数据已补，不再改回手列。待源码形成可审阅同提交后取得真实运行ID/AppleClang/Universal2及DMG静态证据。旧HEAD成功运行不覆盖本地树。继续不执行Mac CTest/应用。

**主任务：** P14.3；旧 Task1 的未验证部分。**前置：** 所需源码形成可审阅提交；本地脏树不会进入远端 Actions。

**Files:** `.github/workflows/macos-dmg.yml`、必要的 `native/CMakeLists.txt`；只记录运行 ID/提交/构件摘要到交接记录。

**Interfaces:** 无 SDL 配置 `BUILD_TESTING=ON`、`arm64;x86_64`、部署11.0。构建该配置的**全部默认目标**，避免手列漏掉新增测试；无 ctest、无应用/测试可执行程序启动。桌面发行配置继续 CPack DMG 和结构检查。

- [ ] 列出 CMake 测试可执行目标，确认 rton/预算/入口信任/需求信任/攻击生命周期/轨道等全覆盖；删除不完整的手列目标门槛。
- [ ] 在含 Task1–6 所需修复的同一提交运行 Actions；仅本机 `/U_WIN32` 通过不宣称 AppleClang 通过。审核请求本身不自动推送私人/未审阅材料。
- [ ] Expected：实际运行 ID、head SHA、AppleClang 构建日志齐全；DMG 两架构、11.0、依赖/rpath、Info.plist、资源、挂载结构与摘要通过。缺发布签名凭据仍只标开发包，不启动验证。
- [ ] 记录并独立提交工作流与元数据，不重做已豁免的 Mac 启动测试。

### Task 8: 继续收集实际存档失败的根因证据

**第二轮后剩余：** 本轮helper受控worker异常产生0xC0000409，不能据此断定历史存档failfast同因。继续按实际失败的句柄/占用者/栈/PDB证据定位；没有新实机失败时保留open。

**主任务：** P02.1/P10.1；旧 Task7。**前置：** 实际失败可观察时处理；不阻塞独立数据与样板工作。

**Files:** `native/src/save.cpp`、`native/tests/{save_failure,progress,first_battle}_test.cpp`、`tools/dev/run_with_dump.py`（仅确需时）；私人 dump 留在 build。

**Interfaces:** 保留 `win32/kind/attempts/target/staged/holders` 诊断；ProcDump/CDB 使用与失败程序匹配的 PDB。600次重试、受控 sharing/readonly 与历史实际失败分开记录。

- [ ] 实际失败时记录占用进程/句柄、原件和临时件、权限、线程/堆栈与发布阶段；保留首次日志及未知字段。
- [ ] 只有明确根因后写对应 RED 并最小修复；若未复现，记录“仍开放”与已排除条件，不提交猜测性修复。
- [ ] Run：对应根因负例、受控失败恢复、并发导入/胜利、未知字段/原字节保留及全套。Expected：实际根因用例 RED→GREEN，而非多跑几次恰好通过。
- [ ] 独立审阅、提交源码与脱敏记录；保持私人证据可恢复。

## 退出并返回完整执行图

- [ ] 同步新审核、覆盖层、NEXT_AI_START_HERE 和主图状态；保持 81 个稳定 ID，不重置旧清单。
- [ ] 设备上线后核对当前版本/核心/档案/画面，继续 P01/P05.1 首个样板身份与受控输入；不清用户档。
- [ ] 样板所选入口/角色/模块切片来源闭合后，继续 P04 原始资源/PAM/音频、P05 运行时波次及事件轨迹、再推广 P06–P13。
- [ ] P12 九类联网服务逐项核实；未调查不等于不可接入。P14 同提交 Windows 安装/便携和 macOS DMG、全量签收才允许声明结束。
