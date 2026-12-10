> **历史计划，已由用户2026-11-15的Windows优先指令及[当前Windows计划](2026-11-15-windows-validation-followup.md)取代。下文保留旧平台与旧验收事实，不作为当前任务入口。**

# 再审核后的剩余修复与样板准入实施计划

> **当前版本：2026-11-13第七轮验证。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用当前会话直接实施。保留Task1–8；Task3的直接矛盾、同类混合歧义、单改字段拒绝有效，仍缺入口四态、全部歧义目标判断及构建可信锚；新增inventory基本核验通过但覆盖负例未闭合。本次只审核/规划，[第六轮快照](2026-11-13-validation-followup-before-v7.md)保留历史。

**Goal:** 让可信原字段进入真实运行路径，并用可重跑负例守住机制判定；关闭所选样板切片后恢复同版对照。

**Architecture:** 保留C++20/SDL3/CMake及PackageGraph。可信来源、解析状态、运行消费和APK对照各自举证；不同sidecar复用同一来源核验合同。没有原包的发行客户端可使用经离线验证并绑定构建的manifest，不要求玩家安装原APK，也不能只检验一段字符串长度就宣称来源可信。

**Tech Stack:** 现有CTest/Python/MSVC/AppleClang、ADB/Craft/Ghidra、ProcDump/CDB、GitHub Actions；不新增发行运行时依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81工作包执行图](2026-11-12-complete-replica-execution-map.md)、[第七轮审核](../../audits/2026-11-13-native-verification-7.md)。这是既定范围内的修订，不重新选择引擎。

## Global Constraints

- Windows10/11 x64安装包和便携包；macOS11+ Universal2 DMG通过Actions编译及结构检查，**不运行Mac应用或CTest**。
- 运行逻辑全部C++；Python/Android仅作离线开发工具。
- 保留未提交树、私人档和首次失败，不reset/clean或整体stage。此计划不授权上传原包/私人样本。
- 本轮全新构建：核心27/27、桌面34/34、OBB78/78、dev12/12、RTON基础6/6通过。新增artifact CTest一项；离线新增3个sun状态和5个inventory测试。第五轮58/60首次失败保留；1809/1797/0/0仍不变。
- 新缺口先用有意义负例RED，再最小修复和适用回归GREEN；已通过子项只保留回归，不能反复重写或改数量掩盖首次失败。
- 本地归档为数据460.1；最后观察的设备组为460.9。本轮`emulator-5554 not found`、ready=false，没有启动原版或模拟器；460.9私有OBB归档第五轮SHA核验保留，本轮未重核或接受为基线。P01.1隔离/自动更新控制完成前不启动采样，不盲目回滚档案或接受新SHA。
- 九类联网服务继续逐项核实。本轮没有新服务可用性证据；设备离线或启动器提示不证明停服。
- 原包SunDropper没有SunValue。天空金额50仍是开发假设，需实际生产者选择路径证据；恢复旧75额外参数不作为原版必做。

## Review Focus

1. 源身份错误时必须拒绝或标untrusted且不能影响被认可的运行路径；格式合法不代表来源相同。
2. 无候选、未解析、歧义、已证实无声明分别记录；不要把图遍历失败改写为不存在。
3. 原始五字段、类型、对象指针及激活链可复查；issue不能留在表里却被mechanism忽略。
4. 局部fixture、真实Catalog入口、完整GUI/回放和同版原版分别验收。
5. 防御性publish锁与实际存档根因分开；Mac工作流配置与同提交CI证据分开。

## 当前状态与执行次序

| Task | 第七轮裁定 | 剩余 |
| --- | --- | --- |
| 1 | 线程协议本地门槛通过 | 接口有变化才补适用回归，Mac编译随Task7 |
| 2 | file身份/精确范围/hash_scope本地门槛通过 | 回归保留；新增sun/wave来源合同归Task3/4 |
| 3 | 直接矛盾/同类太阳歧义/单改字段拒绝已过；inventory基础通过 | 入口四态、混合类别歧义、可信构建锚/原始来源、inventory完整覆盖负例；原版计时/金额仍待证 |
| 4 | 旧walk/scope及部分pins已过，源文件未变 | 实际OBB/entry绑定、typed原值、可解引用pointer |
| 5 | UID/深度/键复制前计费本地门槛通过 | 回归保留，不再重写解析器；迁移语义另在P10 |
| 6 | 完整Battle起点重叠及Boss顺序本地门槛通过 | 回归保留，原版形状/尺寸另需同版采样 |
| 7 | 全默认目标编译配置已具备 | 含当前修复的真实提交与Actions编译/Universal2/DMG证据 |
| 8 | 新锁仅算防御性串行化，根因仍open | 实际失败的句柄/栈及因果RED，不能用后续全绿代替 |

**默认下一批：Task3入口四态 → 全部歧义候选及顺序不变性 → 完善inventory唯一覆盖并接构建可信锚/原始输入 → Task4共用来源和无损定位 → 所选P01/P03切片与P04/P05样板。** Task7在可审阅提交形成后取得CI，Task8未复现时继续独立工作。样板不必等全量2070条未解析边、1743身份全部关闭。

### Task 1: 保留真实线程协议已通过项

**主任务：** P02.1/B01。**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。

- [x] 共享runner、共同gate取消/唤醒、第二线程创建失败、准备/worker异常及收拢join路径已核；本轮全套通过。
- [ ] 仅在触及接口后运行：`ctest --test-dir <新native目录> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂/并发丢进度。当前不安排重写。

### Task 2: 保留file身份与scope门槛

**主任务：** P03.3/P03.5/B02。**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`。

- [x] 合法错误摘要、平移覆盖范围、缺/短file、缺entry及交叉错配已拒绝或untrusted；新增`source.file.hash_scope`错误也返回`source-file:scope`、mechanism=false。
- [x] 1809条真实slot/payload/archive-file及OBB目录身份零差异。
- [ ] 后续来源共用合同修改时跑entrypoint_trust/requirement_trust/catalog/level_support与真实记录核对。已关闭本地项不再列为待修，不能自动把其他sidecar视作同样可信。

### Task 3: 完成状态证据与可信构建绑定

**主任务：** P03.1/P03.4/P03.5/P05/B03。**Files:** 现有`tools/obb/sun_droppers.py`、`test_sun_droppers.py`、`artifacts.py`、`test_artifacts.py`、`native/tests/artifact_test.cpp`；维护`content/native/{sun_droppers,source_manifest,artifacts}.json`及来源ledger。修改`native/src/catalog.{hpp,cpp}`、`native/CMakeLists.txt`及catalog/module_contracts/behavior测试。新增的共用`tools/obb/source_validation.py`、`native/src/content_integrity.{hpp,cpp}`及构建摘要头仍未实现，可提取artifact_test现有SHA核验而非另写一份。GUI/回放完整证据仍涉及`battle_screen.cpp`和`replay.cpp`。

**Interfaces:** 保留`resolve(graph, document) -> (droppers, producers, edges)`及`status_of(droppers, edges) -> (status, evidence)`；resolve须保留所有候选的class/document/object/pointer及owner/source pointer，不能只压成首个class。新增`SunDeclarationStatus{absent,resolved,unresolved,ambiguous}`保存入口声明状态；当前`declaresSunDropper=false`同时包含未解析和歧义，不作absent证据。`SunCadence.status/issue`继续支持保留未知与机制降级。

- [x] 第七轮单独改sun字段0.25、非hex blob、单项document/slot/dropper pointer及no_dropper+非空候选均拒绝；V6-03直接矛盾路径已关闭，正常首落120tick保留。
- [x] 一个已达Dropper+两个同类Other的SunDropper歧义已为ambiguous；同alias未知scope也保留ambiguous。已有正例与actor边处理保留，但未知alias的类型不能靠名字证明是actor，全部候选还需以下修复。
- [x] 新旁置manifest899项/4495字段，与独立原字段一致；sun表900候选/22对象/4500字段仍一致，表/ledger/manifest临时生成相同。1831文件/23角色inventory与当前完整树相同、真实摘要重新核对通过。
- [x] 核心27/27、桌面34/34、OBB78/78。inventory目前只在测试使用；无构建内置锚，无运行时inventory消费，不能把“清单测试通过”当来源信任根已交付。
- [ ] **步骤1，入口四态RED。** 在来源有效的frontyard_1受控副本将entry阳光声明设unresolved或ambiguous并清targets，sun设no_dropper_declared且droppers为空。当前加载接受、无天空、sun-only机制true。加入catalog及联合支持度负例，Expected：未知声明不能作为已证明无声明，机制false且有明确原因；允许保留可加载的未核状态，不让整库因暂缺证据无法审计。
- [ ] **步骤1，四态GREEN。** 解析并保留原始声明状态及激活链；只有完整、经验证链确认无阳光目标才为absent，缺sun tag本身不足。resolved必须唯一且候选匹配；可信resolved声明与no_dropper矛盾时拒绝，入口unresolved/ambiguous保留可加载并明确降级、不升机制。对四态×空/单/多候选测试，保留已过直接矛盾、正常120tick与未知可加载正例。Run：catalog/module_contracts/seed_behaviors、适用全套；审阅形成小提交。
- [ ] **步骤2，全部候选RED。** Modules引用Dropper与Other，objects依次为Level、SunDropper(Dropper)、LawnMower(Other)、SunDropper(Other)。当前只因Other的首个目标为Mower就返回resolved；交换两个Other对象后变ambiguous。加入此成对输入，Expected：两种顺序都ambiguous且保留两个Other目标定位。另测未知scope不同alias；没有非太阳排除证据时保持unresolved，不能因名字Ghost就当actor。
- [ ] **步骤2，解析GREEN。** `resolve`保留完整targets及objclass集合，`status_of`据所有候选和可达链判断太阳相关阻塞，不用targets[0]或alias启发式当类型证据。真正可排除的演员/属性边需有独立分类依据；不把881个resolved含任意blocked边一律当太阳错误。保留同类歧义/无关边/局部与共享正例，临时重生成解释每种状态变化，不能为维持898而忽略差异。Run：sun套件、成对顺序反例、生成物来源核对与OBB全套。
- [ ] **步骤3a，inventory覆盖RED→GREEN。** 在1831行清单中用第一条level完整row替换第二条，保持levels=1809和count不变。当前C++artifacts测试通过、Python --check拒绝，实际只覆盖1808个唯一关卡。让共享核验拒绝重复/缺失/未知路径，role与预期路径集合一致；新增重复路径、换role、漏文件、增文件用例，而非只断言总数。把artifact_test中SHA/逐行核验提取供测试和运行复用，保留真实1831行正例及错误摘要/尺寸拒绝。离线仓库清单与发行包清单职责分开；运行时不能要求安装Python decoder脚本或原APK。
- [ ] **步骤3b，可信锚RED。** 在完整私有副本同时改sun.initial_delay与source_manifest对应值为0.25，再用artifacts.build重生成清单；当前Python --check和C++artifacts均通过，客户端仍首落15且sun-only机制true。补“不重建可信锚时，联合改三份清单仍拒绝”用例。另保留协调entry+sun+manifest locator、合法但错误blob/decoder摘要、package/object矛盾；单文件漂移已过，不重写为唯一来源负例。
- [ ] **步骤3b，原始来源与构建锚GREEN。** `source_validation.py`核实际OBB目录/解压流、blob.starts、已核blob/decoder摘要、entry路径/范围/slot/payload/archive-file，再核所有源对象/类型/五字段/完整声明状态。生成覆盖验证器版本、原始摘要、实际字段/定位/四态及运行表摘要的canonical UTF-8 manifest；把经审阅摘要编译进C++生成头，运行先核manifest原始字节与内置SHA，再核绑定表。CMake不能自动为任意当前旁置文件重算可信锚；合法更新须重做离线核验、审阅及构建。metadata自洽不替代原始验证，当前artifact测试SHA实现可复用，但测试函数不算运行时接线。Task4共享该验证/锚，发行无需原包或开发脚本。
- [ ] **步骤4，完整原版证据。** 正式入口多次天空事件/暂停重开/回放共用经核配置；隔离同版样本或匹配核心路径确认秒/tick、随机和base5/max3原义。天空金额50仍需具体选择路径证据；PowerPropsSunProducer存在多种金额，旧75额外参数不作必做。
- [ ] Run：四态矩阵、全候选顺序不变性、inventory唯一覆盖、原始输入/联合修改负例、临时生成两次、完整CTest/OBB。Expected：正确值与120tick保留，未知不获机制通过，错来源不能借多清单一致获认可；原版compared只由独立采样验收。每步审阅并只提交可审查源码/必要生成物，私人副本和原包不提交。

### Task 4: 波次输入绑定及结构化无损定位

**主任务：** P03.1/P03.4/P05.4/B04。**Files:** `tools/obb/wave_layouts.py`、`test_wave_layouts.py`及与Task3共用的来源核验；通过后才替换`content/native/waves.json`。

本轮源文件摘要未变，沿用第三/四轮已验证缺口，不重复宣称重新跑过全部负例。

- [ ] RED：正确blob/decoder pins但伪entry document/path/offset/hash仍须拒绝；重复/缺失/未知ID、真实OBB目录/解压流错配，均输出创建前失败。不能只记录entrypoints摘要或依赖两项环境变量。
- [ ] 用`read_packages`实际解压流与目录记录绑定blob.starts、slot/payload/archive-file身份；与Task3共用同一核验，不复制两套弱校验。
- [ ] RED：嵌套Waves多引用的pointer按源数组可解引用，例如`.../Waves/0/1`，不插不存在的Entries；malformed长对象、keep=0、bool/null/list保留原JSON值和类型，repr只作附加显示。
- [ ] 保留已过walk引用对、共享manager.document、歧义40、resolved raw_objdata回归；先新build目录生成并解释差异，再替换正式表。当前静态波次仍data_only。
- [ ] Run：OBB套件、独立RTON比较、两次临时生成与source pointer解引用。Expected：真实输入一致、错误输入拒绝、无损原值可复查。独立审阅后再提交所选源码/生成物。

### Task 5: 保留RTON语义与分配前计费门槛

**主任务：** P10.3/P10.4输入基础/B05。**Files:** `native/src/rton.cpp`、`native/tests/rton_test.cpp`、`rton_budget_test.cpp`。

- [x] 二进制UID、混合容器深度、固定节点/展开预算已过；4096字节key、expandedBytes4097时在保留复制前拒绝，观测到的阈值以上分配由2次降至1次。
- [x] 第五轮C++2116文档与3历史档、以及第六轮Python2116全文独立核对证据保留，解析器及源输入摘要未变；第七轮适用CTest通过。3档`migration_verified=false`，本轮未重新导出或重核私人原档。
- [ ] 仅在解析器/预算有变化后运行适用RTON/Android格式回归及独立语料核对。当前不再安排解析器修复；P10业务字段语义仍是独立未完任务。

### Task 6: 保留完整区间首次接触修复

**主任务：** P02.3/P05.2/P09.2/B06。**Files:** `native/src/contact.hpp`、`battle.cpp`、`native/tests/targeting_test.cpp`。

- [x] 候选及排序共享segmentEntry；第五轮完整Battle独立probe保留：普通弹shot3.9、z3.9或4.1、Boss4.5时僵尸掉20、Boss满血，身后Boss无伤害。第七轮适用CTest通过；PF源码共用同一路径，本轮未新增PF重叠动态用例，原版几何仍未验收。
- [ ] 后续碰撞代码有变化时保留targeting/attack_lifecycle/row_attack_bounds/replay与适用全套。内部半宽0.5及Boss形状不作为原版尺寸，P01/P05/P09仍需同版校准；不要为取证再重写已过交点算法。

### Task 7: 同提交Mac编译与DMG证据

**主任务：** P14.3。**Files:** `.github/workflows/macos-dmg.yml`、必要的`native/CMakeLists.txt`及构建元数据。

- [x] BUILD_TESTING=ON无SDL配置构建全部默认目标、Universal2/11.0及元数据的配置具备。
- [ ] 将审阅范围源码/必要生成物形成可复查提交，排除原包/私人证据；按仓库既定发行流程让同提交Actions产生run/head SHA、AppleClang日志、两架构/部署目标、依赖/rpath、Info.plist/资源、DMG验证/挂载及SHA。
- [ ] 本轮只读查最新成功仍run42929528070、旧HEAD abcca37；不证明当前工作树。Expected：同提交真实构建/结构证据；**不执行Mac CTest或应用**。签名/公证凭据另在发行阶段核实，开发包明确标注。

### Task 8: 防御性存档锁不替代真实根因

**主任务：** P02.1/P10.1。**Files:** `native/src/save.cpp`、相关测试、确需时`tools/dev/run_with_dump.py`；dump/PDB私有保存。

- [x] 当前writeSave有新增publish锁，涵盖staging、发布和清理；本轮相关回归通过。仅记录为防御性串行化。
- [ ] 复查新注释的因果断言：recordBattleWin在旧guard内执行read-modify-write，公开API中的replace=true已串行，import采用hard_link；两条并发rename造成历史delete-pending的路径尚未举证。修正过度根因说明或补能到达的确定性RED，不把“加锁后五次通过”当因果证明。
- [ ] 真正失败时捕获目标/临时文件、占用者/句柄/权限、匹配PDB的栈/线程和首次日志；受控sharing/readonly、600次重试及Restart Manager仅算诊断工具。
- [ ] 根因可复现后最小修复，跑因果负例、失败恢复、并发导入/胜利、原字节/未知字段及适用全套。未取得证据继续open，不阻止独立样板工作。

## 返回完整执行图与交接

- [x] 第七轮报告/机器记录/覆盖层/接手入口同步，保留八项编号及81稳定工作包；只更新本轮涉及行。
- [ ] P01.1：保护460.1旧输入，460.9私有OBB第五轮已核93d92e78…；建立隔离实例/副本与更新控制，再明确采样组合及前后身份核对。当前设备未连接，不从历史在线状态推断现在可采样。
- [ ] P04原版资源/PAM/音频、P05完整样板、P06–P13全内容/流程与九类联网继续按81包推进，不把1797初始化当复刻完成。
- [ ] P14由同提交生成并核对Windows安装/便携与macOS DMG，全范围签收后才能声明项目完成。此次审核结束不等于项目结束。

开工时的实施者自报已保留在[第六轮计划快照](2026-11-13-validation-followup-before-v7.md)，不覆盖本轮实测。当前ambiguous允许无本地候选，来源manifest已列入inventory；入口四态、全部候选判断、清单唯一覆盖及构建可信锚仍按Task3继续。
- 第七轮第二批（V7-01…V7-04）：构建内摘要锚（`canonical_sources.hpp` + `Catalog` 三条哈希校验）、
  入口四态与 `sun-declaration:*`、歧义按全部候选类且顺序不变、inventory 唯一路径与关卡集合核对
  均已落地；native 27/27、desktop 34/34、OBB 80/80。参考 OBB/APK 身份仍属开发假设，待设备与同提交 CI。
