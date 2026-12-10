> 第六轮计划原样快照；当前执行入口为[现行八项计划](2026-11-13-validation-followup.md)。

# 再审核后的剩余修复与样板准入实施计划

> **当前版本：2026-11-13第六轮验证。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用用户已选的当前会话直接实施。保留Task1–8；Task1/2/5/6本地门槛通过，Task3测试/标准状态门槛有效，下一批修可信来源、混合候选和矛盾状态。此次只审核/规划，没有改产品逻辑。[上一版快照](2026-11-13-validation-followup-before-v6.md)保留第五轮。

**Goal:** 让可信原字段进入真实运行路径，并用可重跑负例守住机制判定；关闭所选样板切片后恢复同版对照。

**Architecture:** 保留C++20/SDL3/CMake及PackageGraph。可信来源、解析状态、运行消费和APK对照各自举证；不同sidecar复用同一来源核验合同。没有原包的发行客户端可使用经离线验证并绑定构建的manifest，不要求玩家安装原APK，也不能只检验一段字符串长度就宣称来源可信。

**Tech Stack:** 现有CTest/Python/MSVC/AppleClang、ADB/Craft/Ghidra、ProcDump/CDB、GitHub Actions；不新增发行运行时依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81工作包执行图](2026-11-12-complete-replica-execution-map.md)、[第六轮审核](../../audits/2026-11-13-native-verification-6.md)。这是既定范围内的修订，不重新选择引擎。

## Global Constraints

- Windows10/11 x64安装包和便携包；macOS11+ Universal2 DMG通过Actions编译及结构检查，**不运行Mac应用或CTest**。
- 运行逻辑全部C++；Python/Android仅作离线开发工具。
- 保留未提交树、私人档和首次失败，不reset/clean或整体stage。此计划不授权上传原包/私人样本。
- 本轮全新构建：26/26、33/33、OBB70/70、dev12/12、RTON基础6/6通过。第五轮58/60首次失败保留；新增10个阳光测试使总数由60变70。1809/1797/0/0不变。内部回归不等于原版验收。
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

| Task | 第六轮裁定 | 剩余 |
| --- | --- | --- |
| 1 | 线程协议本地门槛通过 | 接口有变化才补适用回归，Mac编译随Task7 |
| 2 | file身份/精确范围/hash_scope本地门槛通过 | 回归保留；新增sun/wave来源合同归Task3/4 |
| 3 | schema2测试、标准状态/冲突门槛及单项locator一致性通过 | 矛盾状态矩阵、混合太阳链、可信来源根、完整入口及原版计时/金额证据仍开放 |
| 4 | 旧walk/scope及部分pins已过，源文件未变 | 实际OBB/entry绑定、typed原值、可解引用pointer |
| 5 | UID/深度/键复制前计费本地门槛通过 | 回归保留，不再重写解析器；迁移语义另在P10 |
| 6 | 完整Battle起点重叠及Boss顺序本地门槛通过 | 回归保留，原版形状/尺寸另需同版采样 |
| 7 | 全默认目标编译配置已具备 | 含当前修复的真实提交与Actions编译/Universal2/DMG证据 |
| 8 | 新锁仅算防御性串行化，根因仍open | 实际失败的句柄/栈及因果RED，不能用后续全绿代替 |

**默认下一批：Task3步骤1矛盾状态矩阵 → 步骤2混合解析链 → 步骤3可信来源根 → Task4共用输入绑定/无损定位 → 所选P01/P03切片及P04/P05样板。** Task7在可审阅提交形成后取得CI，Task8未复现时继续独立工作。样板不必等全量2070条未解析边、1743身份全部关闭。

### Task 1: 保留真实线程协议已通过项

**主任务：** P02.1/B01。**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。

- [x] 共享runner、共同gate取消/唤醒、第二线程创建失败、准备/worker异常及收拢join路径已核；本轮全套通过。
- [ ] 仅在触及接口后运行：`ctest --test-dir <新native目录> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂/并发丢进度。当前不安排重写。

### Task 2: 保留file身份与scope门槛

**主任务：** P03.3/P03.5/B02。**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`。

- [x] 合法错误摘要、平移覆盖范围、缺/短file、缺entry及交叉错配已拒绝或untrusted；新增`source.file.hash_scope`错误也返回`source-file:scope`、mechanism=false。
- [x] 1809条真实slot/payload/archive-file及OBB目录身份零差异。
- [ ] 后续来源共用合同修改时跑entrypoint_trust/requirement_trust/catalog/level_support与真实记录核对。已关闭本地项不再列为待修，不能自动把其他sidecar视作同样可信。

### Task 3: 闭合阳光来源及剩余状态合同

**主任务：** P03.1/P03.4/P03.5/P05/B03。**Files:** `tools/obb/sun_droppers.py`、`test_sun_droppers.py`；新增共用`tools/obb/source_validation.py`和`native/src/content_integrity.{hpp,cpp}`；维护`native/CMakeLists.txt`生成构建内置摘要头；`content/native/sun_droppers.json`与`docs/evidence/sun-dropper-sources.json`；`native/src/catalog.{hpp,cpp}`、`battle.cpp`及catalog/module_contracts/behavior测试。新文件尚未实现；完整入口仍涉及`battle_screen.cpp`和`replay.cpp`。

**Interfaces:** 保留现有`resolve(graph, document) -> (droppers, producers, edges)`、`status_of(droppers, edges) -> (status, evidence)`、`SunCadence.status/issue`及入口locator字段。新增`SunDeclarationStatus{absent,resolved,unresolved,ambiguous}`保留入口原始声明状态；`declaresSunDropper=false`目前兼含未知态，不能作为absent证据。共用来源验证由Task3/4采用同一合同：实际OBB目录/解压流、blob与decoder摘要、entry身份、源对象定位/类型/五字段逐项核对，再与发行构建绑定；运行时不要求玩家安装原APK。五字段对应及原类型/单位按批准设计和前轮合同保留。

- [x] 旧schema测试失配关闭：schema2正例、共享document234/object132和原值2/6/3/0.1/12、local/共享/零候选未解析/歧义测试通过。本轮sun单套14/14，完整OBB70/70。
- [x] 新runtime表和独立来源台账重生成相同：898 resolved/764 unresolved/128 no_dropper_declared/19 ambiguous。实际OBB目录/源身份1809条一致；900份候选记录（22个唯一源对象）4500个字段经独立PyVZ2核值/类型零差异。它们证明当前正例，不替代生成/加载时的来源拒绝门槛。
- [x] 单独改document、slot摘要、dropper document/pointer时加载拒绝；no_dropper_declared+空候选与已声明入口矛盾也拒绝。非hex blob、package、object及真实字段来源仍未核。
- [x] 受控来源有效且仅sun_dropper需求的联合probe：ambiguous/unresolved/冲突issue使mechanism=false；前两者与冲突在750tick无天空事件。base5/max3原值保留，不再钳位继续产出。missing row也不升机制。首关正常120tick正例仍过；原版计时语义未验收。
- [x] 零候选+缺scope/同名歧义分别保持unresolved/ambiguous，旧“查找失败当无声明”子项关闭。已找到一个候选时仍有下述缺口，不能把整项图状态标完成。
- [ ] **步骤1，矛盾状态RED。** 在真实frontyard_1副本只把status改成no_dropper_declared，保留现有单个droppers；当前加载接受、运行无天空、sun-only支持度mechanism=true。把此输入写入catalog_test及联合支持度/行为负例，预期拒绝，不能只测no_dropper_declared+空列表。
- [ ] **步骤1，最小状态矩阵GREEN。** `catalog.cpp`先验证status、候选数量及入口四态：resolved恰一且入口声明可信匹配；no_dropper_declared必须零且入口为已证明absent；入口unresolved/ambiguous不能借当前false布尔证明无声明，未知状态保留且不升机制。对空/非空候选与四态逐一覆盖，尤其别让“非空候选包含正确locator”跳过no_dropper反向拒绝。Run：catalog/module_contracts/seed_behaviors及适用全套，正常120tick不能回退；审阅后形成小提交。
- [ ] **步骤2，混合链RED。** Modules为`RTID(Dropper@CurrentLevel)`与`RTID(Other@CurrentLevel)`；对象有一个Dropper和两个同alias Other的SunDropperProperties。当前reached=1、edges=[resolved,ambiguous]却status=resolved且evidence空。另测已达一个+未知scope。将这两个已复现输入加到`StatusRules`，预期分别ambiguous、unresolved，且有完整必要状态证据。
- [ ] **步骤2，解析优先级GREEN。** 修改`status_of`及必要的resolve证据，使可能改变阳光选择的阻塞/歧义先于“已有一个”完成判断；明确识别与阳光无关且已有充分排除证据的演员/属性边，不能把所有blocked笼统视为阳光错误。当前881个resolved行带任意blocked边只作调查指标。保留原始激活链/候选定位，必要去重不抹去owner/pointer。Run：14项sun测试、混合反例、临时重生成并解释每种状态变化；禁止为维持898数目忽略新证据。
- [ ] **步骤3，可信来源RED。** 保留已过单项document/slot/pointer拒绝；新增非hex blob、错误package/object、合法locator但initial_delay=0.25、以及同时修改entry declared_modules定位和sun定位/字段的负例。当前后两者均能mechanism=true且首落15tick。生成器另测真实blob/decoder但错entry/目录/pins，预期写输出前拒绝。不能只断言两个sidecar相等。
- [ ] **步骤3，共用来源合同GREEN。** 在`source_validation.py`集中校验实际`read_packages`目录/解压流与blob.starts、预期blob/decoder摘要、entry文档/路径/范围/slot/payload/archive-file；再核dropper document/object/pointer、objclass及五字段值/类型属于该已声明激活链。生成UTF-8、键排序、固定序列化的canonical manifest，覆盖验证器版本、原始输入摘要、实际字段/locator/声明状态、entry与sun表摘要。将经审阅manifest的SHA-256编译进C++生成头，`content_integrity`先核其原始字节摘要与内置值，再核表与字段绑定；构建不得自动信任并重签任意当前旁置文件。加入联合改sun表+旁置manifest但不重建可信锚必须拒绝的负例，更新合法数据须重新离线核验、审阅并构建。发行无需原包，Task4复用同一验证结果及锚，避免第三份可互改的旁置凭据。
- [ ] **步骤4，完整入口与原版证据。** 正式入口的多次天空事件/暂停重开/回放共用经核配置；以隔离同版样本或匹配核心路径确认秒/tick、随机及base5/max3原义。PowerPropsSunProducer有0/5/10/25/50/60/75等金额，金额50仍待具体天空选择路径证据；旧75额外参数不作必做。
- [ ] Run：状态矩阵、混合链、原始来源正负例、临时表/ledger两次生成及完整CTest/OBB套件。Expected：当前正确值与120tick保留，未知/矛盾不获机制通过，错字段/来源不能借一致locator获认可；原版compared仍由独立采样验收。审阅后只提交可审查源码/必要生成物，保留私人证据。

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
- [x] 第五轮C++2116文档与3历史档独立核对证据保留、解析器及源输入摘要未变；本轮Python2116再次零差异，适用CTest通过。3档`migration_verified=false`，本轮未重新导出或重核私人原档。
- [ ] 仅在解析器/预算有变化后运行适用RTON/Android格式回归及独立语料核对。当前不再安排解析器修复；P10业务字段语义仍是独立未完任务。

### Task 6: 保留完整区间首次接触修复

**主任务：** P02.3/P05.2/P09.2/B06。**Files:** `native/src/contact.hpp`、`battle.cpp`、`native/tests/targeting_test.cpp`。

- [x] 候选及排序共享segmentEntry；第五轮完整Battle独立probe保留：普通弹shot3.9、z3.9或4.1、Boss4.5时僵尸掉20、Boss满血，身后Boss无伤害。第六轮适用CTest通过；PF源码共用同一路径，本轮未新增PF重叠动态用例，原版几何仍未验收。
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

- [x] 第六轮报告/机器记录/覆盖层/接手入口同步，保留八项编号及81稳定工作包；只更新本轮涉及行。
- [ ] P01.1：保护460.1旧输入，460.9私有OBB已重核93d92e78…；建立隔离实例/副本与更新控制，再明确采样组合及前后身份核对。当前设备未连接，不从历史在线状态推断现在可采样。
- [ ] P04原版资源/PAM/音频、P05完整样板、P06–P13全内容/流程与九类联网继续按81包推进，不把1797初始化当复刻完成。
- [ ] P14由同提交生成并核对Windows安装/便携与macOS DMG，全范围签收后才能声明项目完成。此次审核结束不等于项目结束。

## 第七轮开工状态（第六轮审核 V6）

- V6-02 已修：候选让位于仍开放的太阳边，重生成计数不变（898/764/128/19），合成用例三条（候选+歧义、候选+未解析、候选+仅演员阻塞）覆盖真实语料没有的组合。
- V6-03 已修：`catalog.cpp` 先做「状态 × 候选」矩阵（resolved 恰一、no_dropper 必空、unresolved 必空、ambiguous 不得为空），再比对 locator，三条负例已进 `catalog_test`。
- V6-01 部分修复：新增 `content/native/source_manifest.json`（899 条，含 archive/document/slot/offset/length/payload 与五个解码值）；`Catalog` 要求该文件、摘要必须是真 hex、且行值、槽位、offset、长度、payload 与 entrypoint 和 manifest 双向一致。运行时不读 APK/OBB。
- 仍未做：V6-01 的「字段篡改」端到端负例已覆盖（0.25 秒被拒），但 manifest 自身尚未纳入 `artifacts.json` 的制品清单；Task 3 步骤 5 的正式入口金额、Task 4 输入绑定、Task 8 根因仍 open；参考设备离线，不得从历史在线状态推断可采样。
- 第七轮第一批补充：`content/native/artifacts.json`（1,831 行 / 23 role）与 `artifact_test` 已落地，
  C++ 侧自行实现 SHA-256 逐行复核；V7 甲类的「清单可信」一项可关闭，OBB/APK/设备身份仍按开发假设记录。
