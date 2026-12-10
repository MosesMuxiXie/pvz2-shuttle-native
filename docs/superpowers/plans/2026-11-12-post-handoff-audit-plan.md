# 晚间审核后的信任边界与回归修复计划

> **2026-11-13 验收修订：** 本计划之后已有实现，不能再把下文“尚未执行”当当前状态。经[新独立审核](../../audits/2026-11-13-native-reaudit.md)，Tasks1–6 均有部分有效修复，但各自完整门槛仍未关闭；Task7 根因仍开放。按[剩余修复计划](2026-11-13-validation-followup.md)继续，不重做已通过部分。下方未勾选合同保留为原验收要求。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans。保持当前会话直接实施，不重新询问引擎/联网/macOS范围。本轮用户要求审核及调整计划，下面实现任务尚未执行；不要把审核用probe当修复已通过。

**Goal:** 先关闭新审核发现的可复现缺陷与不可靠取证路径，再用正确的局部依赖推进首个完整同版样板。

**Architecture:** 复用当前C++20/SDL3/CMake与PackageGraph，不另造宽松解析器。加载与能力必须fail closed，诊断/格式/单元测试/原版对照分别记录。

**Tech Stack:** 现有C++/CTest、离线Python、MSVC、AppleClang编译工作流、ProcDump/CDB；不增加发行Python依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81工作包执行图](2026-11-12-complete-replica-execution-map.md)、[本轮审核与复现](../../audits/2026-11-12-native-fresh-audit.md)。

## Global Constraints

- 当前基线为工作树而非远端HEAD；保存首次失败、来源和源码摘要，不覆盖未提交工作或原版档案。
- Windows10/11 x64；macOS11+ Universal2，**只编译/检查，不启动Mac应用**。新增测试编译门槛不改变该约定。
- 不把5个implemented声明、1713个计划、1797可初始化当同版完成；mechanism/compared仍为0。
- 修复都先用真实加载或真实动作负例观察RED，再改源码，适用全套回归GREEN后记录；本轮已有probe证据可转成独立回归，不直接修改其预期来通过。

## Review Focus

1. 来源字段单独改变但格式仍合法：Task2逐字段文件加载负例。
2. 重复别名、跨scope、未激活对象、无损字段：Task3不任选对象，旧统计不能作唯一真值。
3. 辅助tag/伪handler/缺字段绕过合同：Task4对全部路径fail closed。
4. 方向、几何与跨帧连续碰撞：Task5保留正向、跨排和最近目标回归。
5. 文件小但展开大、线程未全部启动、平台guard不对称：Task1/6/7在受控资源和生命周期边界验证。

### Task 1: 可移植测试与线程创建失败

**对应主任务：** P02.1、P14.3。**前置：** 无，可先独立修复。

**Files:** `native/tests/save_failure_test.cpp`、`native/tests/progress_test.cpp`、必要的`native/tests/thread_start_test.cpp`/测试辅助、`native/CMakeLists.txt`、`.github/workflows/macos-dmg.yml`。

**Interfaces:** Win32的sharing/readonly用例留在对应条件分支；便携分支独立创建并成功写入自己检查的文件。线程启动有失败取消协议，所有已启动线程能离开等待并join。

- [ ] 重现非Windows分支`readOnly`未定义；同时覆盖该分支的通关字段检查不应读取从未写入的文件。本机`/U_WIN32`只作快速分支负例，最终需要AppleClang编译目标。
- [ ] 为“首线程真实启动、次线程启动注入失败”写有超时的失败用例；失败应返回诊断并收拢线程，不terminate/挂在barrier。不能只把thread换成jthread。
- [ ] 修正guard与线程启动/等待取消/退出，保留Win32原档保留、权限拒绝及共享失败回归。
- [ ] 新增Mac `BUILD_TESTING=ON`、两架构/11.0部署目标的**构建测试目标**步骤；不调用ctest、不启动应用，原DMG检查仍保留。工作流尚未跑时只报本地验证。
- [ ] Run：两套CMake构建/CTest、线程失败用例、授权范围内的新Mac编译工作流。Expected：Windows现有及新增用例通过，非Windows不再有编译错误，Mac实际运行ID绑定新提交。没有Mac运行不能声称该CI门槛关闭。

### Task 2: 关卡、需求、入口的完整来源交叉绑定

**对应主任务：** P03.3/P03.5。**前置：** 已有entrypoints和requirements表，当前已可直接实施。

**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/entrypoints_test.cpp`、新增`native/tests/entrypoint_trust_test.cpp`、`native/CMakeLists.txt`；必要时`tools/obb/entrypoints.py`及其专用测试。

**Interfaces:** `loadCatalog`对level/requirement/entry的package、release/synthetic、document、archive path、offset、slot/payload长度和摘要验证一致；为需求保留交叉验证所需字段。兼容旧内容加载不等于允许缺来源时宣称mechanism完整。

- [ ] 复制一个有效单关fixture，逐个变更extra.source、extra.package、payload digest/length、slot length、document/path；每次格式合法但来源矛盾必须拒绝。
- [ ] 测试重复ID、重复记录、缺来源、未知文档、缺表的降级；不只对现有正确数据assert字段相等。
- [ ] 修加载器和离线连接表的输入摘要；错误包含关卡/字段/来源路径，不能默默选一边。
- [ ] Run：新增负例、entrypoints、requirement_trust、catalog、全部CTest；并对1809份真实记录重做交叉比较。Expected：负例拒绝，真实记录仍全一致，逐关聚合等于全局审计。

### Task 3: 波次提取回到已声明、作用域和无损路径

**对应主任务：** P03.1/P03.4/P05.4。**前置：** PackageGraph与原包/解码器身份已具备，不必等待全部角色实现。

**Files:** `tools/obb/wave_layouts.py`、`test_wave_layouts.py`、`package_graph.py`（只在有依据时扩展）；`content/native/waves.json`、`docs/evidence/wave-plans.md`。

**Interfaces:** 活跃WaveManager通过关卡声明/可达引用链选定，WaveAction通过`PackageGraph.resolve`返回resolved/ambiguous/missing/unindexed等状态，保留reference/scope/targets/source pointer。多manager条件未核实要保留候选，不选扫描第一项。

- [ ] 用小内存文档写失败用例：同包2个同名动作、外scope同名动作、前一个manager未声明而后一个已声明、共享manager、本地/跨包循环。
- [ ] 增加布尔/小数/无效行、未知字段/动作、零权重/延迟的无损用例；不能用`int(row)`或None抹去原始异常。
- [ ] 实现作用域/激活与原始字段保留；核验blob/OBB目录/entrypoints/decoder的摘要一致，不把path标签当实际验证。
- [ ] 输出到新审计目录重建并解释全部差异，特别核对本轮40次重复动作和19条声明/扫描差异。不能继续把旧135/8140/781等硬编码数作为唯一正确性证明。
- [ ] Run：合成负例、真实样本、46项工具基线及完整独立RTON比较。Expected：不存在未解释的首项选择或错误scope的resolved；真实变更都有来源。通过前不接入C++运行时。

### Task 4: 能力合同与辅助标签统一验证

**对应主任务：** P03.5。**前置：** Task2来源信任；与Task3可分开开发，但共同决定波次升级资格。

**Files:** `native/src/catalog.*`、必要的新`native/src/module_contracts.*`、`native/tests/module_contracts_test.cpp`、`tools/obb/module_contracts.py`及专用测试。

**Interfaces:** capability声明不能高于已注册的C++处理器能力；原始/辅助tag规范化有显式映射。所有进入mechanism判定的tag均经同一验证，不因已经预填就跳过。

- [ ] 复现night辅助标签缺合同仍mechanism=true；再测未知tag、缺fields/activation、空或伪handler、非implemented状态、有效合同与源字段未消费。
- [ ] 修统一检查和真实处理器/字段消费的绑定；数据只加载的wave_manager保持data_only，直到运行时实际接入并通过相应原始字段合同。
- [ ] Run：真实加载负例、全部115类合同与1809关审计、全部CTest。Expected：负例不能提高mechanism；当前真实数据不凭元数据声明升级成已对照。

### Task 5: 直射Boss的水平、方向与跨帧命中

**对应主任务：** P02.3/P05.2/P09.2。**前置：** 当前targeting框架即可，不等待所有Boss/角色。

**Files:** `native/src/battle.cpp`、`native/tests/targeting_test.cpp`或新增`projectile_bounds_test.cpp`、`native/CMakeLists.txt`。

**Interfaces:** 以弹体旧位置→新位置的有向线段与实际目标范围判定；不会损伤严格位于弹体后方的Boss，同排/前向/跨帧穿越仍有效。目标类别共用明确几何/阵营规则。

- [ ] 将审核fixture转成RED用例：Boss x4.5、射手col7、右侧僵尸触发射击，90tick Boss损伤应为0；现值14次。
- [ ] 增加Boss在前方、跨过目标边界、普通僵尸更近、不同排、普通/PF连发、铲除后的已飞弹体等正负例。
- [ ] 修几何条件，不能只按“Boss总在最右侧”的假设补特殊分支。原版精确碰撞形状仍由样板证据另行校准。
- [ ] Run：targeting/attack_lifecycle/row_attack_bounds、独立回放与全部CTest。Expected：身后0命中，原本应命中的路径保留，固定输入事件可复跑。

### Task 6: 原生RTON全局展开预算

**对应主任务：** P10.3/P10.4前置输入基础。**前置：** 现有RTON全部语义与独立比较保持通过。

**Files:** `native/src/rton.{hpp,cpp}`、`native/tests/rton_test.cpp`、Android格式审计回归、说明文档。

**Interfaces:** 新增可注入`RtonLimits`（或等价类型），保留原API默认调用；保留64MiB文件、256层、单容器100万项限制，增加默认总值节点100万、展开字符串/键/缓存复制总预算64MiB。上述新默认是工程资源约束，不是原版格式常量；在分配/复制前检查并做溢出安全计算。

- [ ] 用可注入1MiB等小预算测试缓存引用/对象键/嵌套容器展开超限明确失败；小于预算的同形输入应通过，不能靠真实OOM验证。
- [ ] 保留本轮16,665→2,113,536字节的小样本作为放大事实；测试全局预算跨容器累加、缓存初建/引用都收费，失败含偏移/预算原因。
- [ ] 实现预算，默认调用保持兼容；不要在每次递归或新容器重置计数。
- [ ] Run：全部格式/恶意小输入回归、2116文档C++/Python独立比较及3真实档审计。Expected：真实数据仍零差异、原档不改；超限在分配前以确定错误拒绝，产品摘要不泄露私人字段值。

### Task 7: 真实存档间歇失败仍需根因闭合

**对应主任务：** P02.1/P10.1。**前置：** Task1线程诊断可保留；使用本次或新生成的匹配PDB，独立fixture。

**Files:** `native/src/save.cpp`、`native/tests/{save_failure,progress,first_battle}_test.cpp`、必要的取证辅助；不修改真实玩家档案。

- [ ] 保留旧首次AccessDenied和0xC0000409记录、当前600重试/分类改动，列出已验证的控制锁/readonly与尚未定位的真实失败区别。
- [ ] 在实际失败点记录目标/临时文件/进程与句柄权限、调用栈、线程状态和发布操作；分清共享冲突、只读属性、ACL/删除权限、第三方句柄，不从MoveFileEx错误码单独猜根因。
- [ ] 根因能重现后写对应RED用例并最小修复；若尚不能重现，只改善诊断并维持open，不把延长等待称修复。
- [ ] Run：受控失败与恢复、原字节/未知字段保留、并发导入/不同胜利、线程启动失败、适用完整回归。Expected：根因对应负例先失败后通过，诊断不丢、无悬挂/terminate、原件可恢复。

## 本批退出后如何继续

- [ ] 更新新审核结果和scope覆盖层，保留旧快照/首次失败；按职责审阅并形成可追溯提交，不整体提交原包、私人档或临时dump。
- [ ] P05.1–P05.4的前置只要求**所选样板的入口、演员、模块切片**闭合。未解决的其他2070边/1743身份继续P03并在P13全量验收，不阻塞第一条正确竖向对照。
- [ ] 恢复模拟器后先核对实际前台/参考组合，再取得真实首关/Day5分别绑定的样本；不重复出生年月、不清档。带音频基准和P04样板资源可同步推进。
- [ ] Android字段c的普通拾币/读写路径、pbi/pli、世界进度等仍按P10.3逐项取证，未获新证据前保持migration_verified=false。
- [ ] 七项修复通过也不等于完整复刻；继续总执行图P04–P14的全部发布范围与验收条件。
