> 第四轮计划原样快照；当前执行入口为[现行八项计划](2026-11-13-validation-followup.md)。

# 再审核后的剩余修复与样板准入实施计划

> **当前版本：2026-11-13第四轮验证。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用当前会话直接实施。保留Task1–8编号；Task1本地通过，Task5语义及Task2摘要/范围已过；当前先修完整区间碰撞和正式入口字段消费。本次只审核/规划，未实施这里的产品修复。旧步骤见[上一版快照](2026-11-13-validation-followup-before-v4.md)。

**Goal:** 关闭实际输入/执行路径的剩余门槛，按可信原字段恢复首个同版样板推进。

**Architecture:** 保留C++20/SDL3/CMake与PackageGraph。元数据一致性、原字节核验、运行消费及APK对照分别举证，不用两个相同白名单替代消费证明。原版字段以匹配blob的对象为准。

**Tech Stack:** 现有C++/CTest、离线Python/MSVC/AppleClang、ADB/Craft/Ghidra、ProcDump/CDB、GitHub Actions；不增加发行依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)、[第四轮审核](../../audits/2026-11-13-native-verification-4.md)。历史合同见[第一份七项计划](2026-11-12-post-handoff-audit-plan.md)，不是重新选引擎。

## Global Constraints

- Windows10/11 x64安装/便携；macOS11+ Universal2 DMG由Actions构建，**不启动Mac应用或CTest**。
- 运行逻辑全部C++；离线工具可用Python/Android，不成为发行运行时依赖。
- 保存未提交树、首次失败、参考组合和私人档；不reset/clean，不整体stage原包/档案/dump。
- 当前26/26、33/33、60+12、6个基础用例通过；1809/1797/0/0。内部测试/合同声明不等于原版验收。
- 新负例先RED，再最小修复并适用回归GREEN；已过子项保留，不反复重做；每项独立审阅及提交。
- 联网九类服务仍全范围核实。未调查/启动器检测更新提示不证明停服或可用。
- 原版23份SunDropperProperties均无SunValue；撤回旧导入假设。旧75参数不作原字段证据，恢复该额外配置不作为原版必做；当前固定50同样必须补实际天空生产者选择证据。
- 设备在本轮启动器运行期间从数据460.1漂移到460.9，OBB变更，末次环境ready=false；旧本地输入仍作为归档基线。P01.1先建立隔离副本/自动更新控制、记录两组来源并明确对照组合，再进行APK玩法采样；不自动回滚档案或改配置让新SHA“匹配”。离线修复可继续。

## Review Focus

1. 二进制UID不得走UTF-8文本验证，array/object/混合深度一致（Task5）。
2. 合法摘要但错误身份、仅覆盖而不相同的范围不得可信（Task2/4）。
3. 源字段先确认存在，再证明归一化及运行消费（Task3）。
4. 同一形状用于候选及首次交点，不能混用0.22/0.5（Task6）。
5. worker/启动失败归档与真实存档failfast分开；Mac配置与实际运行分开（Task1/7/8）。

## 当前状态与执行次序

| Task | 当前裁定 | 剩余 |
| --- | --- | --- |
| 1 | 本地门槛通过 | 保留共享runner/异常/同步回归；随Task7验证可编译 |
| 2 | 合法摘要/精确范围及缺来源门槛已过 | source.file.hash_scope拒绝 |
| 3 | 新表1809行、首关夹具五字段静态比对通过 | 共享激活链/正式入口接线/天空生产者证据；不把1793扫描missing当无模块 |
| 4 | walk/scope、pins必填、唯一序号已过 | 实际OBB/入口绑定、typed原值和真实源pointer |
| 5 | binary UID及数组深度回归已过 | key保留副本在复制前收费，小型分配回归 |
| 6 | 仅近边缘筛选有回退 | 起点重叠取t=0，完整Battle回归不能只测辅助函数 |
| 7 | 全默认编译配置已具备 | 同提交AppleClang/Universal2/DMG真实运行证据 |
| 8 | 根因open | 实际存档故障的占用者/栈证据 |

默认先Task6，再Task3正式入口/共享绑定与Task4严格输入；Task2/5小修独立完成。Task1不重做。Task7待可审阅源码提交，Task8无法复现时保持open并继续独立工作。样板只依赖所选入口/演员/模块切片，不等全量2070边/1743身份全部关闭。

### Task 1: 保留已通过的真实线程协议

**主任务：** P02.1；B01。**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。

**Interfaces:** 当前`ConcurrentTask=function<void(const atomic<bool>&)>`、`ThreadFactory=function<thread(function<void()>)>`、`runConcurrent(span<const ConcurrentTask>, const ThreadFactory&=defaultThreadFactory, StartGate*=nullptr) -> ConcurrentRunResult`；共同gate由runner负责取消/唤醒，tasks协作退出。

- [x] 共享runner用于progress；第二创建失败、准备复制的标准异常、worker异常返回诊断并收拢线程；同一起点与故障测试通过。
- [x] 第三轮独立probe：worker正常报告失败，无异常进程退出；第二factory失败正确返回并join；26项原生回归通过。
- [ ] 后续触及这些接口时重跑：`ctest --test-dir build/native -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂、并发进度不丢失。当前无需重写；Mac编译证据随Task7取得。

### Task 2: file身份从格式/包含升级到一致性

**主任务：** P03.3/P03.5；B02。**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`。

**Interfaces:** 保留`LevelRequirement.filePath/fileOffset/fileLength/fileDigest/trustedSource/sourceIssue`及`inspectLevelSupport`。当前archive-file与payload对应关系先按1809条真实记录确认；不完整旧格式可加载但不升mechanism。

- [x] 合法错误file摘要、平移覆盖范围已untrusted且不能升mechanism；缺entry/file/短file及旧交叉负例仍通过，1809真实来源一致。
- [ ] RED：`wrong_archive_file_scope_is_untrusted`，仅把source.file.hash_scope改为aligned-slot/unknown，implemented-only fixture当前仍true；修后拒绝或明确untrusted+mechanism=false。
- [ ] 解析并验证file子块scope=archive-file；缺字段的旧格式可降级，但不能伪装成可信。外层aligned-slot不能代替子块scope。
- [ ] Run：entrypoint_trust/requirement_trust/catalog/level_support及1809来源核对。Expected：新scope负例闭合，已过摘要/范围不回退。独立审阅并提交小修。

### Task 3: 用实际原字段修正能力消费合同

**主任务：** P03.5/P05；B03。**前置：** Task2所选来源切片。**Files:** 新增的`tools/obb/sun_droppers.py`、`test_sun_droppers.py`、`content/native/sun_droppers.json`、`native/src/catalog.cpp`、`native/src/battle_screen.cpp`、`native/src/replay.cpp`及正式入口回归；继续维护 `tools/obb/module_contracts.py`、`native/src/module_contracts.cpp`、`content/native/capabilities.json`、实际负责导入的`tools/obb_build_content.py`或小型独立转换器、`native/src/battle.*`、`native/tests/behavior_test.cpp`及离线转换测试。

**Interfaces:** 从源objdata到现有Battle extra的已知对应为：InitialSunDropDelay→first_sun；SunCountdownBase→sky_sun_interval；SunCountdownRange→sky_sun_range；SunCountdownIncreasePerSun→sky_sun_increase；SunCountdownMax→sky_sun_cap。每项保留document/object/pointer、原类型/单位及转换依据；具体秒/tick含义由同版证据确认，不从名字猜。

- [x] 已独立核对：document234/object132五字段2/6/3/0.1/12与native首关夹具一致；新sidecar1809来源ID/slot摘要一致，重新生成相同。
- [ ] RED：`production_and_replay_use_same_level_sun_cadence`。实际runFirstBattle取Catalog.levels，first_battle/replay取native夹具；当前首落分别tick270/120。让正式入口和对照回放取得同一份已核配置，不能仅断言测试夹具已有五字段。
- [ ] 用PackageGraph从所选关卡声明解析实际共享/local dropper；候选表1793个missing只表示局部扫描没找到，重命名/分层状态，别生成“无阳光模块”。保留实际object/pointer/原类型/单位；ambiguous与missing分开计数。
- [ ] 将已解析五字段转换结果接入规范LevelDefinition；GUI/回放及E2E使用同一入口。若保留其他测试fixture，明确它只测局部行为，不冒充正式路径。先所选切片，不全量默认覆盖1809关。
- [ ] 加入已声明真实边界lunarrainbowmarket_75：base5/max3。核原计时语义后决定如何消费，不能因当前cap<base校验而静默丢弃源输入；未接线前不称现有运行回归。
- [ ] 天空金额须证明具体选择路径：原包PowerPropsSunProducer有0/5/10/25/50/60/75等Amount，SunProducer50存在不等于天空总选50。用匹配代码路径或隔离同版样本补证；当前50标开发假设。恢复旧75可选参数不作为原版必做，这一额外计划约束在本轮撤销。
- [ ] 纠正C++/Python合同旧SunInterval/SunValue字段名，记录每关所需字段及实际消费；seed_bank也按真实对象核对。证据不足可下调内部声明，不为维持5个implemented而补虚假凭据。
- [ ] Run：真实转换样本、GUI同入口/headless事件回归、behavior/module_contracts/level_support及全套。Expected：正式路径消费真实字段，输入变化对应时间事件，未知项开放；原版compared仍需独立证据。独立审阅/提交。

### Task 4: 波次输入绑定及结构化无损定位

**主任务：** P03.1/P03.4/P05.4；B04。**Files:** `tools/obb/wave_layouts.py`、`test_wave_layouts.py`；通过后才替换`content/native/waves.json`及证据报告。

**Interfaces:** `verify_sources`扩为使用实际OBB目录/解压流、blob、decoder、entrypoints的交叉记录；pins从已核实参考manifest取得。每条源pointer必须能在原JSON解引用；malformed保存JSON原值，repr仅可附加用于显示。

- [ ] RED：正确blob/decoder pins+伪entry document/path/offset/hash仍必须拒绝；补重复/缺失/未知ID、OBB解压流或目录错配，输出文件创建前失败。
- [ ] 使用`read_packages`返回的解压流SHA/目录offset/path/length与blob.starts、slot/payload/archive-file摘要绑定，不仅打印entrypoints SHA或要求两项环境变量。
- [ ] RED：同波多条引用的pointer在源Waves数组可逐条定位；实际源是嵌套列表时用`.../Waves/0/1`，不要插入不存在的Entries段。malformed长对象含keep=0、布尔/null/list均保留原JSON类型。
- [ ] 保留已过walk引用对、共享manager.document、歧义40、resolved raw_objdata回归；先重生成到新的build目录解释差异，再替换正式表。
- [ ] Run：`python -m unittest discover -s tools/obb -p 'test_*.py'`，独立RTON比较、两次临时生成。Expected：真实输入一致、错配拒绝、可复查源pointer；无新运行时消费前仍data_only。
- [ ] 独立审核并提交生成器/必要sidecar，不把静态计划数当玩法验收。

### Task 5: 保留语义修复，补key副本分配前计费

**主任务：** P10.3/P10.4输入基础；B05。**Files:** `native/src/rton.cpp`、`native/tests/rton_test.cpp`、`rton_budget_test.cpp`。

**Interfaces:** 保留`RtonLimits`及现有默认64MiB、depth256、单容器/总value节点100万。文本与原始二进制读取分开，二者仍受输入/必要保留副本预算；容器深度对object/array统一。隐式根计数与测试明确同一口径，不能靠自算最小额度替代值/类型正例。

- [x] Numeric UID含ff/NUL等按二进制读取成功，真正文本仍验证UTF-8；4层array配depth1拒绝；2116文档与3历史档独立比较通过。
- [ ] RED：`key_retained_copy_checks_budget_before_allocation`：4096字节未缓存键、expandedBytes4097，允许首次原字串分配，拒绝保留副本；当前预算拒绝前有2次大分配，应只允许第一份。使用小型分配观测或相应可注入计费边界，不做OOM试验。
- [ ] 在key.get<std::string>()复制前用已有key长度检查/扣预算；保留已通过计费、缓存、UID、depth、总节点、padding、真实正例，不再次重写解析器。
- [ ] Run：RTON/Android格式、适用全套与2116/3档独立比较。Expected：小分配负例闭合，0语义差异，原档SHA不变。独立审阅并提交小修。

### Task 6: 用完整区间处理起点重叠和接触顺序

**主任务：** P02.3/P05.2/P09.2；B06。**Files:** `native/src/battle.cpp`、`contact.hpp`（必要时）、`native/tests/targeting_test.cpp`。

**Interfaces:** 为候选计算同一有向线段与同一目标区间的首次交点/参数；起点已重叠取0，再用现有确定性等距规则。当前0.22/0.5只作内部模型，不声称原版尺寸。

- [ ] RED：完整Battle的`projectile_start_inside_zombie_hits_at_zero`：shot3.9→4.0167，z.x3.9（另测4.1），Boss.x4.5，damage20。当前Boss掉20、僵尸不变；预期僵尸掉20、Boss不变。这个例子在旧0.22/新0.5模型均重叠，不靠更改常数争辩。
- [ ] 在contact.hpp提供`segmentEntry(double from, double to, double low, double high) -> optional<double>`，返回[0,1]首次交点；起点在区间内返回0，区间完全在行进方向身后不命中。候选和排序用同一结果。
- [ ] 正常弹/PF路径调用同一形状计算；保留确定性等距规则。改掉runContactWindow把重叠排除当正确的断言，并从完整Battle观察伤害，不能只对firstContact手工列表自证。
- [ ] 覆盖Boss重叠、穿越区间、边界接触、不同排、交换远近、身后与适用pierce；形状仍需原版校准，内部半宽0.5不作原版尺寸。
- [ ] Run：targeting/attack_lifecycle/row_attack_bounds/replay与全部CTest。Expected：完整Battle的重叠例闭合，无未解释回放变化；独立审阅/提交。

### Task 7: 取得同提交Mac编译与DMG证据

**主任务：** P14.3。**Files:** `.github/workflows/macos-dmg.yml`、必要的`native/CMakeLists.txt`及构建元数据记录。

**Interfaces:** 已有BUILD_TESTING=ON无SDL配置构建全部默认目标、arm64;x86_64、11.0；桌面CPack DMG结构校验及元数据。无需再次实现或手列目标；不运行Mac应用/CTest。

- [x] 配置具备全部默认编译目标与构建元数据，旧手列漏目标已修。
- [ ] 审阅所需源码/元数据形成真实提交；不整体提交原包/私人证据。让同提交Actions产生运行ID、AppleClang日志、两架构/11.0、依赖/rpath、Info.plist、资源、镜像/挂载及SHA记录。
- [ ] Expected：实际run/head SHA与源码对应；未跑继续pending，旧HEAD运行42929528070不是工作树证明。缺发行签名凭据只标开发包，免启动约定不变。

### Task 8: 真实存档间歇失败仍保持证据门槛

**主任务：** P02.1/P10.1。**Files:** `native/src/save.cpp`、相关存档测试、`tools/dev/run_with_dump.py`（确需时）；dump/PDB私人保存。

- [ ] 实际失败时取得目标/临时件、占用者/句柄/权限、堆栈/线程及匹配PDB，保留首次日志。受控sharing/readonly、600重试与Restart Manager诊断不当真实根因。
- [ ] 只有根因可复现后写RED并最小修复；Task1通过不自动关闭历史0xC0000409。未新复现继续open，继续独立来源/样板工作。
- [ ] Run：对应根因负例、失败恢复、并发导入/胜利、原字节/未知字段保留及全套。Expected：实际根因用例RED→GREEN，非反复重跑恰好通过。

## 返回完整执行图及交接

- [ ] 同步第三轮报告/覆盖层/NEXT_AI_START_HERE，保留旧快照和81稳定ID；每项记录实际命令、源码摘要、输入及未决证据。
- [ ] emulator-5554已恢复但数据漂移到460.9，新OBB组只观察归档、未接受。执行P01.1：保护旧460.1输入，检查新OBB归档SHA，建立隔离实例/副本与自动更新控制；明确组别后再启动/采样，采样前后比对全部身份。没有点击更新不保证启动器不后台修改数据；不清档或盲目还原。
- [ ] P04原始资源/PAM/音频、P05运行时波次/轨迹、P06–P13全量内容、P12九类联网核实继续推进，不把初始化1797当原版对照。
- [ ] P14同提交Windows安装/便携与macOS DMG、全范围签收后才能声明项目结束。
