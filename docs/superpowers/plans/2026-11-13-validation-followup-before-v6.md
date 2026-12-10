> 第五轮计划原样快照；当前执行入口为[现行八项计划](2026-11-13-validation-followup.md)。

# 再审核后的剩余修复与样板准入实施计划

> **当前版本：2026-11-13第五轮验证。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用用户已选的当前会话直接实施。保留Task1–8；Task1/2/5/6本地门槛通过，下一批先修schema2测试与阳光来源/状态门槛，再推进波次。此次只审核和规划，没有实施下列产品修复。[上一版快照](2026-11-13-validation-followup-before-v5.md)保留原记录。

**Goal:** 让可信原字段进入真实运行路径，并用可重跑负例守住机制判定；关闭所选样板切片后恢复同版对照。

**Architecture:** 保留C++20/SDL3/CMake及PackageGraph。可信来源、解析状态、运行消费和APK对照各自举证；不同sidecar复用同一来源核验合同。没有原包的发行客户端可使用经离线验证并绑定构建的manifest，不要求玩家安装原APK，也不能只检验一段字符串长度就宣称来源可信。

**Tech Stack:** 现有CTest/Python/MSVC/AppleClang、ADB/Craft/Ghidra、ProcDump/CDB、GitHub Actions；不新增发行运行时依赖。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[81工作包执行图](2026-11-12-complete-replica-execution-map.md)、[第五轮审核](../../audits/2026-11-13-native-verification-5.md)。这是既定范围内的修订，不重新选择引擎。

## Global Constraints

- Windows10/11 x64安装包和便携包；macOS11+ Universal2 DMG通过Actions编译及结构检查，**不运行Mac应用或CTest**。
- 运行逻辑全部C++；Python/Android仅作离线开发工具。
- 保留未提交树、私人档和首次失败，不reset/clean或整体stage。此计划不授权上传原包/私人样本。
- 本轮全新构建：26/26、33/33通过；OBB **58/60，2失败**，dev12/12、RTON基础6/6通过。1809/1797/0/0不变。内部回归不等于原版验收。
- 新缺口先用有意义负例RED，再最小修复和适用回归GREEN；已通过子项只保留回归，不能反复重写或改数量掩盖首次失败。
- 本地归档为数据460.1；最后观察的设备组为460.9。本轮`emulator-5554 not found`、ready=false，没有启动原版或模拟器；460.9私有OBB归档SHA重核一致。P01.1隔离/自动更新控制完成前不启动采样，不盲目回滚档案或接受新SHA。
- 九类联网服务继续逐项核实。本轮没有新服务可用性证据；设备离线或启动器提示不证明停服。
- 原包SunDropper没有SunValue。天空金额50仍是开发假设，需实际生产者选择路径证据；恢复旧75额外参数不作为原版必做。

## Review Focus

1. 源身份错误时必须拒绝或标untrusted且不能影响被认可的运行路径；格式合法不代表来源相同。
2. 无候选、未解析、歧义、已证实无声明分别记录；不要把图遍历失败改写为不存在。
3. 原始五字段、类型、对象指针及激活链可复查；issue不能留在表里却被mechanism忽略。
4. 局部fixture、真实Catalog入口、完整GUI/回放和同版原版分别验收。
5. 防御性publish锁与实际存档根因分开；Mac工作流配置与同提交CI证据分开。

## 当前状态与执行次序

| Task | 第五轮裁定 | 剩余 |
| --- | --- | --- |
| 1 | 线程协议本地门槛通过 | 接口有变化才补适用回归，Mac编译随Task7 |
| 2 | file身份/精确范围/hash_scope本地门槛通过 | 回归保留；新增sun/wave来源合同归Task3/4 |
| 3 | schema2共享解析及首落接线有效 | 步骤1-4 已完成（schema2 合同、来源四态、mechanism 门槛、冲突值不驱动天空）；步骤5 天空金额原版证据仍 open |
| 4 | 旧walk/scope及部分pins已过，源文件未变 | 实际OBB/entry绑定、typed原值、可解引用pointer |
| 5 | UID/深度/键复制前计费本地门槛通过 | 回归保留，不再重写解析器；迁移语义另在P10 |
| 6 | 完整Battle起点重叠及Boss顺序本地门槛通过 | 回归保留，原版形状/尺寸另需同版采样 |
| 7 | 全默认目标编译配置已具备 | 含当前修复的真实提交与Actions编译/Universal2/DMG证据 |
| 8 | 新锁仅算防御性串行化，根因仍open | 实际失败的句柄/栈及因果RED，不能用后续全绿代替 |

**默认下一批：Task3步骤1测试恢复 → 步骤2/3来源与状态门槛 → Task4共用输入绑定/无损定位 → 所选P01/P03切片及P04/P05样板。** Task7在可审阅提交形成后取得CI，Task8未复现时继续独立工作。样板不必等全量2070条未解析边、1743身份全部关闭。

### Task 1: 保留真实线程协议已通过项

**主任务：** P02.1/B01。**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。

- [x] 共享runner、共同gate取消/唤醒、第二线程创建失败、准备/worker异常及收拢join路径已核；本轮全套通过。
- [ ] 仅在触及接口后运行：`ctest --test-dir <新native目录> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂/并发丢进度。当前不安排重写。

### Task 2: 保留file身份与scope门槛

**主任务：** P03.3/P03.5/B02。**Files:** `native/src/catalog.{hpp,cpp}`、`native/tests/entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`。

- [x] 合法错误摘要、平移覆盖范围、缺/短file、缺entry及交叉错配已拒绝或untrusted；新增`source.file.hash_scope`错误也返回`source-file:scope`、mechanism=false。
- [x] 1809条真实slot/payload/archive-file及OBB目录身份零差异。
- [ ] 后续来源共用合同修改时跑entrypoint_trust/requirement_trust/catalog/level_support与真实记录核对。已关闭本地项不再列为待修，不能自动把其他sidecar视作同样可信。

### Task 3: 阳光schema2测试、来源与运行状态闭合

**主任务：** P03.1/P03.4/P03.5/P05/B03。**Files:** `tools/obb/sun_droppers.py`、`test_sun_droppers.py`、来源校验共用辅助文件（按职责提取）、`content/native/sun_droppers.json`、`native/src/catalog.{hpp,cpp}`、`battle.*`、`module_contracts.cpp`、对应C++测试；完整入口核验涉及`battle_screen.cpp`、`replay.cpp`。

**Interfaces:** 五字段仍为InitialSunDropDelay→initial_delay、SunCountdownBase→countdown_base、SunCountdownRange→countdown_range、SunCountdownIncreasePerSun→increase_per_sun、SunCountdownMax→countdown_max。保留原值/类型、document/object/pointer、引用激活链、可信来源和issue；单位/计时/生产者选择必须由匹配版本证据确认。

- [x] PackageGraph已用于共享/local解析；表为898 resolved/910 no_dropper_declared/1 ambiguous。按实际OBB目录重建路径标签后1809行相同，正式表与重新生成相同。这里只证明当前生成一致性，不是原版行为验收。
- [x] 真实Catalog的frontyard_1与native同ID夹具首落均tick120、金额50，旧270/120分裂关闭；合同改为实际五字段。此证据不覆盖完整GUI录像/全段回放或原版天空金额。
- [x] **步骤1，恢复真实测试合同。** 首次失败保留在第五轮`obb-tests.log`：`test_fields_are_the_shipped_ones`和`test_frontyard_one_matches_the_export`仍按schema1断言。改为断言schema2共享源document234/object132、五个原值2/6/3/0.1/12和类型、可复查pointer；加local、共享、缺声明、未知scope、同名歧义正负例，不能只删除失败断言。先跑`python -m unittest discover -s tools/obb -p 'test_sun_droppers.py'`再完整OBB套件。 → 已完成（schema2 合同：共享 document 234/object 132、五值与原类型、可复查 pointer、七条状态规则、七条表规则；OBB 70/70）
- [x] **步骤2，来源绑定RED→GREEN。** 当前64个非hex字符、错误blob/package/document/slot及源object/pointer均能加载；错误来源+initial_delay0.25使首落tick15。以这些已复现输入写负例，另补blob/decoder/entry错配在生成输出前拒绝。共用Task4的可信manifest：实际OBB目录/解压流、blob、decoder摘要、entry document/path/offset/length/slot/payload/archive-file、所引用源对象/指针逐项一致，不能只把sidecar自身SHA当预期来源。离线可信manifest与发行构建绑定，运行时消费相同验证结果。 → 已完成（状态四分为 resolved/ambiguous/unresolved/no_dropper_declared；运行表仅留来源三元组，账本存 activation chain；catalog 校验 document/slot/declared dropper/candidate/反向声明；错误来源全部拒绝）
- [x] **步骤3，解析状态与mechanism RED→GREEN。** 缺LevelModules namespace或同名别名歧义现在都因droppers为空变成no_dropper_declared；区分已证实无声明、未解析、歧义。保存完整必要激活链，别只截前12条展示记录作凭据。所选模块需要cadence时，缺/歧义/untrusted/issue不得升mechanism。现有受控sun-only需求中ambiguous无天空事件仍mechanism=true，必须形成真实Catalog/Battle/支持度联合负例。 → 已完成（unresolved、ambiguous、no-row、issue 均写入 unsupported，mechanism 不再借用模块状态；module_contracts 回归三项）
- [x] **步骤4，冲突原值与计时证据。** lunarrainbowmarket_75真实base5/max3；Catalog已记issue，但Battle以max(3,5)变成5秒间隔且mechanism仍true。保留原值并明确未确认状态，先阻止其作为已实现凭据；若保留开发近似须显式标注。用对应核心调用链或隔离同版样本确认顺序/上限/随机语义，再决定正式消费，不能靠钳位消除冲突。 → 已完成（保留 base5/max3 原值，仅 resolved 且无 issue 才驱动天空；删去 max(3,5) 钳位；runSunCadence 断言 600 tick 无天空阳光）
- [ ] **步骤5，完整入口与金额证据。** 从正式入口采集多次天空事件/暂停重开/回放，与headless共用经验证配置；绑定输入和随机条件。PowerPropsSunProducer存在0/5/10/25/50/60/75等金额，SunProducer50对象存在不证明天空固定选它。补匹配代码选择路径或隔离原版对照；未知保持开发假设。
- [x] Run：适用C++behavior/module_contracts/level_support/entrypoint回归、schema2/来源生成测试、两次临时生成差异说明，再跑全套。Expected：错误来源不被认可、不驱动被认可的运行；歧义/冲突不提高机制，真实正例不回退。审阅后才替换生成物/更新状态，不凭这一步提升原版compared。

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
- [x] 当前C++及Python对2116文档与独立解码器类型/值零差异；3历史档格式通过、原档SHA不变，`migration_verified=false`。
- [ ] 仅在解析器/预算有变化后运行适用RTON/Android格式回归及独立语料核对。当前不再安排解析器修复；P10业务字段语义仍是独立未完任务。

### Task 6: 保留完整区间首次接触修复

**主任务：** P02.3/P05.2/P09.2/B06。**Files:** `native/src/contact.hpp`、`battle.cpp`、`native/tests/targeting_test.cpp`。

- [x] 候选及排序共享segmentEntry；普通弹完整Battle起点重叠t=0实测通过，PF源码共用同一路径。本轮普通弹：shot3.9、z3.9或4.1、Boss4.5时僵尸掉20、Boss满血；身后Boss无伤害。旧缺口已关闭，未声称新增PF完整Battle重叠动态用例。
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

- [x] 第五轮报告/机器记录/覆盖层/接手入口同步，保留八项编号及81稳定工作包；只更新本轮涉及行。
- [ ] P01.1：保护460.1旧输入，460.9私有OBB已重核93d92e78…；建立隔离实例/副本与更新控制，再明确采样组合及前后身份核对。当前设备未连接，不从历史在线状态推断现在可采样。
- [ ] P04原版资源/PAM/音频、P05完整样板、P06–P13全内容/流程与九类联网继续按81包推进，不把1797初始化当复刻完成。
- [ ] P14由同提交生成并核对Windows安装/便携与macOS DMG，全范围签收后才能声明项目完成。此次审核结束不等于项目结束。
