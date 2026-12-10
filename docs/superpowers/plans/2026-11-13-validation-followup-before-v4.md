# 再审核后的剩余修复与样板准入实施计划

> **历史快照：第四轮修订前。** 当前按[现行计划](2026-11-13-validation-followup.md)和[第四轮审核](../../audits/2026-11-13-native-verification-4.md)执行；不重做已过UID/数组及file身份修复。

> **当前版本：2026-11-13第三轮验证。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用当前会话直接实施。保留Task1–8编号；Task1本地通过，其余只补下列剩余条件。本次只审核/规划，未实施这里的产品修复。旧步骤见[修订前快照](2026-11-13-validation-followup-before-v3.md)。

**Goal:** 关闭实际输入/执行路径的剩余门槛，按可信原字段恢复首个同版样板推进。

**Architecture:** 保留C++20/SDL3/CMake与PackageGraph。元数据一致性、原字节核验、运行消费及APK对照分别举证，不用两个相同白名单替代消费证明。原版字段以匹配blob的对象为准。

**Tech Stack:** 现有C++/CTest、离线Python/MSVC/AppleClang、ADB/Craft/Ghidra、ProcDump/CDB、GitHub Actions；不增加发行依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)、[第三轮审核](../../audits/2026-11-13-native-verification-3.md)。历史合同见[第一份七项计划](2026-11-12-post-handoff-audit-plan.md)，不是重新选引擎。

## Global Constraints

- Windows10/11 x64安装/便携；macOS11+ Universal2 DMG由Actions构建，**不启动Mac应用或CTest**。
- 运行逻辑全部C++；离线工具可用Python/Android，不成为发行运行时依赖。
- 保存未提交树、首次失败、参考组合和私人档；不reset/clean，不整体stage原包/档案/dump。
- 当前26/26、33/33、56+12、6个基础用例通过；1809/1797/0/0。内部测试/合同声明不等于原版验收。
- 新负例先RED，再最小修复并适用回归GREEN；已过子项保留，不反复重做；每项独立审阅及提交。
- 联网九类服务仍全范围核实。未调查/启动器检测更新提示不证明停服或可用。
- 原版23份SunDropperProperties均无SunValue；撤回旧导入假设。sky_sun_value=75仅为桌面参数测试，不作原字段证据。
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
| 2 | 缺来源降级及旧交叉字段已过 | 合法file摘要与精确范围绑定 |
| 3 | 归一化参数可用；原字段凭据未闭合 | 纠正原字段合同，证明实际五字段转换/消费 |
| 4 | walk/scope、pins必填、唯一序号已过 | 实际OBB/入口绑定、typed原值和真实源pointer |
| 5 | 旧计费/正例修复有效，发现新回归 | binary UID、嵌套array/混合深度优先 |
| 6 | 旧近目标及身后例已过 | 候选范围与排序交点一致 |
| 7 | 全默认编译配置已具备 | 同提交AppleClang/Universal2/DMG真实运行证据 |
| 8 | 根因open | 实际存档故障的占用者/栈证据 |

默认先Task5，再2/3/4/6；独立项可调序。Task1不重做。Task7待可审阅源码提交，Task8无法复现时保持open并继续独立工作。样板只依赖所选入口/演员/模块切片，不等全量2070边/1743身份全部关闭。

### Task 1: 保留已通过的真实线程协议

**主任务：** P02.1；B01。**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。

**Interfaces:** 当前`ConcurrentTask=function<void(const atomic<bool>&)>`、`ThreadFactory=function<thread(function<void()>)>`、`runConcurrent(span<const ConcurrentTask>, const ThreadFactory&=defaultThreadFactory, StartGate*=nullptr) -> ConcurrentRunResult`；共同gate由runner负责取消/唤醒，tasks协作退出。

- [x] 共享runner用于progress；第二创建失败、准备复制的标准异常、worker异常返回诊断并收拢线程；同一起点与故障测试通过。
- [x] 第三轮独立probe：worker正常报告失败，无异常进程退出；第二factory失败正确返回并join；26项原生回归通过。
- [ ] 后续触及这些接口时重跑：`ctest --test-dir build/native -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂、并发进度不丢失。当前无需重写；Mac编译证据随Task7取得。

### Task 2: file身份从格式/包含升级到一致性

**主任务：** P03.3/P03.5；B02。**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`。

**Interfaces:** 保留`LevelRequirement.filePath/fileOffset/fileLength/fileDigest/trustedSource/sourceIssue`及`inspectLevelSupport`。当前archive-file与payload对应关系先按1809条真实记录确认；不完整旧格式可加载但不升mechanism。

- [ ] RED：`valid_wrong_file_digest_blocks_mechanism`，仅把file.sha256换成另一合法64位摘要；implemented-only seed_bank需求当前仍true，修后拒绝或untrusted+mechanism=false。
- [ ] RED：`shifted_covering_file_is_not_same_identity`，fileOffset-1/fileLength+1；再测fileLength+1、hash_scope错误，不能因覆盖payload而可信。
- [ ] 对当前已核实archive-file==payload的条目绑定精确offset/length/digest/path/hash_scope；需要不同关系的来源必须有实际原字节依据。避免uint64加法回绕。跨表一致不等于原件加密认证，原字节哈希由导入/离线验证另证。
- [ ] 保留缺entry/缺file/短file、旧合法payload/slot/path矛盾、重复需求拒绝；不要把降级加载成功误当mechanism通过。
- [ ] Run：`ctest --test-dir build/native -C Release -R 'entrypoint|requirement|catalog|level_support' --output-on-failure`；1809条实际slot/payload/archive-file/入口比较。Expected：新负例闭合，真实记录零差异。
- [ ] 独立审核并只提交该任务文件与脱敏记录。

### Task 3: 用实际原字段修正能力消费合同

**主任务：** P03.5；B03。**前置：** Task2所选来源切片。**Files:** `tools/obb/module_contracts.py`、`native/src/module_contracts.cpp`、`content/native/capabilities.json`、实际负责导入的`tools/obb_build_content.py`或小型独立转换器、`native/src/battle.*`、`native/tests/behavior_test.cpp`及离线转换测试。

**Interfaces:** 从源objdata到现有Battle extra的已知对应为：InitialSunDropDelay→first_sun；SunCountdownBase→sky_sun_interval；SunCountdownRange→sky_sun_range；SunCountdownIncreasePerSun→sky_sun_increase；SunCountdownMax→sky_sun_cap。每项保留document/object/pointer、原类型/单位及转换依据；具体秒/tick含义由同版证据确认，不从名字猜。

- [ ] RED：选真实DefaultSunDropper及一个不同配置，走实际导入→catalog→Battle，核对首落/间隔/增长/上限事件，不能仅手填extra。增加零值、范围/单位边界；缺字段/未消费路径不得升机制。
- [ ] 纠正合同中未从原包确认的SunInterval/SunValue等字段声明；保留sky_sun_value作为桌面可配置参数，但其75用例不再宣称原包含SunValue。确认来源前不强制导入不存在的字段。
- [ ] 核对seed_bank真实对象字段及其导入，停止用进度公式/旧deck长度当原版参数。允许先下调未经证明的implemented声明，不能为固定5个声明而伪造凭据。
- [ ] 保留handler/tag/activation/status校验；增每关“所需原字段/实际转换/消费”的判定，JSON与C++两张白名单一致不是消费证明。
- [ ] Run：离线转换负例、behavior/module_contracts/level_support、全套与逐关聚合。Expected：实际参数变化影响对应事件，未知字段显式开放；声明数量随实证更新、总和仍115，不自动提高compared。
- [ ] 独立审核/提交；保留原SunValue假设被撤回的记录。

### Task 4: 波次输入绑定及结构化无损定位

**主任务：** P03.1/P03.4/P05.4；B04。**Files:** `tools/obb/wave_layouts.py`、`test_wave_layouts.py`；通过后才替换`content/native/waves.json`及证据报告。

**Interfaces:** `verify_sources`扩为使用实际OBB目录/解压流、blob、decoder、entrypoints的交叉记录；pins从已核实参考manifest取得。每条源pointer必须能在原JSON解引用；malformed保存JSON原值，repr仅可附加用于显示。

- [ ] RED：正确blob/decoder pins+伪entry document/path/offset/hash仍必须拒绝；补重复/缺失/未知ID、OBB解压流或目录错配，输出文件创建前失败。
- [ ] 使用`read_packages`返回的解压流SHA/目录offset/path/length与blob.starts、slot/payload/archive-file摘要绑定，不仅打印entrypoints SHA或要求两项环境变量。
- [ ] RED：同波多条引用的pointer在源Waves数组可逐条定位；实际源是嵌套列表时用`.../Waves/0/1`，不要插入不存在的Entries段。malformed长对象含keep=0、布尔/null/list均保留原JSON类型。
- [ ] 保留已过walk引用对、共享manager.document、歧义40、resolved raw_objdata回归；先重生成到新的build目录解释差异，再替换正式表。
- [ ] Run：`python -m unittest discover -s tools/obb -p 'test_*.py'`，独立RTON比较、两次临时生成。Expected：真实输入一致、错配拒绝、可复查源pointer；无新运行时消费前仍data_only。
- [ ] 独立审核并提交生成器/必要sidecar，不把静态计划数当玩法验收。

### Task 5: 优先修复RTON两个新增回归

**主任务：** P10.3/P10.4输入基础；B05。**Files:** `native/src/rton.cpp`、`native/tests/rton_test.cpp`、`rton_budget_test.cpp`。

**Interfaces:** 保留`RtonLimits`及现有默认64MiB、depth256、单容器/总value节点100万。文本与原始二进制读取分开，二者仍受输入/必要保留副本预算；容器深度对object/array统一。隐式根计数与测试明确同一口径，不能靠自算最小额度替代值/类型正例。

- [ ] RED：`numeric_rtid_binary_uid_not_utf8`，合法UID ff000000，独立解码结果RTID(1.2.000000ff@S)，C++必须成功且一致；另测含NUL/高位字节组合，不能弱化真正文本UTF-8拒绝。
- [ ] 拆分有预算的raw bytes与UTF-8 text路径，numeric UID读4原始字节后生成hex；保留派生RTID结果的分配前计费。
- [ ] RED：`nested_arrays_obey_depth`，4层array配depth1必须拒绝；object/array交替、空容器、刚好限额/多一层均覆盖。只用2–4层小限额，不做深栈/内存耗尽实验。
- [ ] 递增真实容器深度，不按key/value标量加层；修后保留256对象层、UTF-8、varint、缓存初建/召回、padding与总节点回归。key副本分配前计费也需核查。
- [ ] Run：RTON/Android格式回归、2116文档逐slot与独立解码器比较、3私人档审计且原SHA不变。Expected：新合成负例/正例符合预算和语义，真实0差异；2.1MB压缩展开在64MiB内默认可解，不以压缩比认定非法。
- [ ] 独立审核并提交。实际corpus通过不能替代两个受支持分支的回归。

### Task 6: 同一形状决定候选及接触顺序

**主任务：** P02.3/P05.2/P09.2；B06。**Files:** `native/src/battle.cpp`、`contact.hpp`（必要时）、`native/tests/targeting_test.cpp`。

**Interfaces:** 为候选计算同一有向线段与同一目标区间的首次交点/参数；起点已重叠取0，再用现有确定性等距规则。当前0.22/0.5只作内部模型，不声称原版尺寸。

- [ ] RED：`boss_edge_precedes_zombie_edge`，shot3.9→4.0167、Boss中心4.45、僵尸中心4.2，按当前候选半径0.22应先伤Boss20、僵尸不变。当前先伤僵尸是筛选0.22/排序0.5不一致。
- [ ] 同一个交点计算同时决定能否命中及排序；不能只改排序常数。若整体改变碰撞形状，需明确内部模型与原版校准依据，并相应更新候选和测试。
- [ ] 保留z3.9、z4.1挡弹、身后Boss、起点重叠、交换远近、等距/跨排/pierce适用回归。
- [ ] Run：targeting/attack_lifecycle/row_attack_bounds/replay和全套。Expected：各类目标按同一几何模型选择，回放差异有说明；原版形状仍待样板取证。
- [ ] 独立审核并提交。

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
