# 第十四轮后Windows/data460.9实施计划

> **For agentic workers:** Use superpowers:executing-plans；按用户既有选择在当前会话实施。先读第十四轮报告和当前差异，保留Task1–8及81个稳定工作包。本轮只核验并更新文档，没有修产品代码。

**Goal:** 完成Windows10/11 x64原生C++高精度复刻。第一阶段产出首个真正通过独立原版完整对照的样板，随后覆盖全部可达内容与Windows发行。

**Architecture:** C++20、SDL3、CMake保持。离线工具使用Python/ADB/Craft Anything/Ghidra；发布运行时不依赖这些工具。原始参考身份、派生内容版本、运行时实际输入、独立原版验收分开留证。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest、Python unittest、PowerShell7/5.1、Inno Setup。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[本轮报告](../../audits/2026-11-17-windows-verification-14.md)、[完整执行图](2026-11-12-complete-replica-execution-map.md)、[全部未完范围](../../handoff/windows-remaining-2026-11-16.md)。旧[第十三轮计划](2026-11-17-windows-validation-followup-13.md)保留历史；其中批次A“全部关闭”和B的部分画面描述以本轮纠正为准。

## 本轮改变了什么

- W12-01已测ZIP边界关闭；W12-02在调用者提供独立可信摘要的合同下关闭。保留回归，下一批不重复实现。
- W12-03部分完成：已知太阳别名的外部未知声明会产生歧义；任意未知别名仍可能被忽略，且生成器和来源校验重建漏传词表，存在不同结果。
- W12-04部分完成：缺失OBB等基本I/O已有结构化错误；合法JSON的错误结构、坏RTON/归档仍可能抛异常，CLI不能稳定输出JSON。
- W12-05增加选择时/当前版本记录；真实两项派生摘要准确，历史仍unattributed。伪造verified、错误reference ID和历史摘要目前没有被拒绝。
- 参考克隆实例1/emulator-5556可用，完整身份匹配；原实例0/emulator-5554停止。更新控制、计时/输入/音频合同尚未完成。
- 三份采集文件完整性通过；画面只有5台割草机，100为截图时阳光，第二张战斗截图没有跳过对话框。没有证明初始阳光、30钻石跳过、无选卡流程或实际加载的关卡ID。
- 新跑OBB133/133、开发工具49/49、核心定向7/7、桌面定向4/4、RTON6/6；新ZIP复用第十二轮构建，一帧通过。全量C++29/29和桌面38/38仍是第十二轮证据。

## 执行约束

1. 当前只做Windows；用户暂缓的平台工作不作为当前阻塞。115模块、1809入口、1743角色身份、24流程、9类联网范围保留，不按初始化率报完成率。
2. 不reset/clean、不整体stage、不覆盖原玩家档。HEAD不代表现有未提交实现；跨机先交接源码、私有输入和build证据清单。
3. 原始组合固定APK460/data460.9/core460.10。原包保持只读；不得通过重签摘要、清数据或改参考来消除差异。
4. 原版测量使用独立配置`C:/Users/xiemu/.codex/tools/pvz-shuttle/environment-reference.json`。先做只读身份检查；采样前后完整身份一致，操作只落参考测试档。不得用默认5554配置误判克隆离线。
5. 不把目录名、人工context或采集器complete当画面/行为证明；静态候选、实际加载身份、现场可见事实分别记录。原版是本项目SHUTTLE APK，不能用普通版规则替代它。
6. 所选样板只要求其入口/演员/模块/资源切片闭合；2070条未解析可达边及1743身份的全量处置属于后续推广，不是首个样板的全量前置。

## 下一批到最终交付的顺序

| 批次 | 工作 | 退出条件 |
| --- | --- | --- |
| A剩余 / Task3 | 未知语义一致、异常输入合同、版本历史证据校验 | 本轮反例变为正式RED→GREEN；真实1809/900 full继续通过；不会伪报完成 |
| B1 / P01+P03+P05 | 冻结参考、绑定实际入口、连续取证 | 加载ID/路径与文档、模块和覆盖来源明确；有从开始前到结算/重启的受控样本 |
| B2 / P04+P05+P11 | 最小原生指定关卡入口、对应资源和真实流程 | 相同入口/档案/卡组/输入可重放；导航、战斗、暂停/失败/结算、保存恢复完成独立对照 |
| C / P06–P12 | 机制族→角色族→场地/小游戏/Boss/全部世界，补长期进度和产品/服务 | 每个MOD/ACT/LVL/UI/NET有源证据、实现、边界测试和同版验收；未知有明确处置 |
| D / P13+P14 | 全量组合、性能和Windows正式交付 | 全可达内容签收；同提交ZIP/Setup；干净Win10/11安装/互动/升级卸载与档案恢复通过 |

本轮没有编造工期；首个样板拿到真实节奏/资源成本后再估算全量。不能把“再审核一轮”作为下一实施批次。

**批次B进展（2026-11-17）：** B1入口归属证据已建（行为匹配、身份未证，见[`b1-entry-attribution.md`](../../audits/2026-11-17-b1-entry-attribution.md)）；B2的启动合同与`--battle-facts`已落地并跑过核心30/30、桌面39/39；首份独立对照记录为[`compared-frontyard-5.json`](../../audits/2026-11-17-compared-frontyard-5.json)（4 match / 2 mismatch / 3 unverified）。仍未闭合：从开始前到结算/重启的连续原始样本、首帧初始阳光、`conveyor_seed_bank`实现、原版第五张卡（冰莴苣）、`frontyard_5`的原生渲染截图。

### Task 1: 保留线程与确定性协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`、`native/src/replay.*`。

- [x] 第十二轮全套已有证据；本轮原生输入无变化，没有重复全部线程套件。
- [ ] 仅当受影响代码变化时回归线程启动/进度/首战/存档失败；新原版样板记录随机种子、事件顺序、暂停/重开与30/60/120显示速率结果。失败保留首次日志，不靠重跑绿关闭。

### Task 2: 原生信任合同与指定入口

**Files:** `native/src/catalog.{hpp,cpp}`、`battle_screen.{hpp,cpp}`、`main.cpp`、相关catalog/entrypoint_trust/level_support/first_battle测试。

- [x] 本轮7项核心定向、4项桌面定向通过；canonical header及内容字节未变化。
- [x] **B1先行：** 证据链已建：[`2026-11-17-b1-entry-attribution.md`](../../audits/2026-11-17-b1-entry-attribution.md)。运行时只给出显示标题`你的房子 - 第 5 天`+坟场贴图/5行/5割草机/4张共用卡片价格；日志仅加载`tutorial4`与`draper_1794397581`两张表，没有任何一行命名关卡表或`YOURHOUSE5`。静态候选`frontyard_5`/doc2040/`PACKAGES/LEVELS/YOURHOUSE5.RTON`（slot `655a9794…`、payload `c1f0e715…`）能解释全部可见特征，`frontyard_67`（doc2041/`YOURHOUSE50.RTON`）不能；结论记为**行为匹配、身份未证**，不得据此签收。
- [x] **B2 RED：** 改动前`native/src/battle_screen.cpp:runFirstBattle`只有`catalog.levels.find(levelId)`+`throw "Unknown level: "`，既不检查入口来源也不检查可玩性；`--play-first`固定走`catalog.firstBattleLevel()`（curated`frontyard_1`），样板入口`frontyard_5`没有任何受控通道。当前分类实测：`start_contract supported=1797 unplayable=12 untrusted=0 missing=0`（`carnival_79`为不可玩样例），说明拒绝路径真实可达而不是摆设。
- [x] **B2 GREEN：** 复用Catalog/`inspectLevelSupport`，新增`StartDecision decideStart(catalog, id)`（`native/src/catalog.cpp:1399`）四类判定`missing/untrusted/unplayable/supported`，`supported`才返回`allowed=true`并把`approximations`一并交出；`runFirstBattle`改为先判合同再取关卡；CLI新增`--start-contract <content> <id>`与`--battle-facts <content> <id>`（后者输出document/archive_path/payload_sha256/初始阳光/卡片/割草机/波数等可引用事实）；新测试`start_contract`（`native/tests/start_contract_test.cpp`）对1809个入口逐个断言类别、allowed与理由一致。默认curated首关仍是开发fixture，未取得签收。
- [x] 验证同一level ID和内容SHA真正被消费；运行相关核心/桌面回归。只有原生接口/数据/编译锚变化才新建干净构建并跑阶段全套。证据：`--battle-facts content frontyard_5`回显doc2040/`YOURHOUSE5.RTON`/payload`c1f0e715…`；`ctest build\native` 30/30（152.48s，含`start_contract`），`ctest build\desktop` 39/39（198.93s）。首份对照记录：[`2026-11-17-compared-frontyard-5.json`](../../audits/2026-11-17-compared-frontyard-5.json)（9项：4 match / 2 mismatch / 3 unverified）。

### Task 3: 关闭剩余来源与版本合同

**Files:** `tools/obb/sun_droppers.py`、`source_validation.py`、`content_version.py`及各自测试；`docs/evidence/content-current.json`、来源报告与受影响生成物。

**Interfaces:** 保持`verify(..., mode='full', *, expected_entries_sha256=...)`和CLI `--expected-entries-sha256`。期望值取独立批准记录，不取被测表；保留`complete/errors/checked`结构与四态词汇。历史证据字段的严格schema在测试中固定，不用任意路径存在代替证据匹配。

- [x] **语义RED：** 固定本轮同一documents/paths下generator=ambiguous、validator rebuild=resolved的最小用例；已知Dropper+`Other@NoSuchNamespace`无类型排除证据也不能resolved。枚举多声明、已知非太阳类型、未知作用域、direct/wrapped和scope覆盖。证据：`build/audit/find_divergence.py`（放进2116长度真实path表后generator与rebuild在1809行上0差异，说明分歧是潜在而非常驻）；`probe_unindexed.py`（246行含unindexed_scope边，全部Zombie*/AwardConfig，一刀切会把246行翻掉）；`probe_unknown_alias.py`（只有38行引用archive根本没声明的别名，`ChooseLilypadsTip@LevelModules`在chinesegarden_*）。
- [x] **语义GREEN：** 生成/重建共享同一词表和类型判定合同，未知声明只有在目标类型被证明不相关时才能排除。保留理由、原始reference、pointer及状态；不靠别名拼写穷举。临时重生成并逐项解释四态变化；当前898/546/226/139不是必须维持的答案。证据：`sun_droppers.declared_classes()`给出archive自身类型词表，`status_of(..., *, declared)`必需关键字；`source_validation.rebuild()`用同一张表；`test_an_undeclared_alias_is_not_excluded`/`test_a_declared_non_sun_alias_is_excluded`/`test_status_refuses_to_guess_without_the_declared_table`；重生成860/546/236/167，48行移动（38 resolved→ambiguous、10 ambiguous→unresolved），移动行唯一变化字段是`status`。
- [x] **错误RED：** 覆盖manifest根为数组、entries/ledger行null、`slot_length`错误类型；坏RTON缺DONE、截断pgsr、损坏压缩数据；既有缺OBB和JSON语法错继续通过。CLI非0且stdout可解析、complete=false，不能只有traceback。证据：新增6例（missing archive/blob、malformed manifest/entry table、bad RTON、corrupt compression）；先红后绿，`Ran 25 ... FAILED (errors=1)`→`OK`。
- [x] **错误GREEN：** 解析前校验根、每行、必填字段和整数边界；在decoder/归档边界转换明确的`RtonError`、`struct.error`、`zlib.error`及I/O/格式错误。不要全吞`Exception`掩盖编程错误。partial同样不能把坏格式记完整。证据：`row_problem()`校验根/行/必填/整数（bool拒绝）；wrapper只捕获`(OSError, ValueError, struct.error, zlib.error, RtonError)`；`test_source_validation.py`31例OK（178.8s）。
- [x] **版本RED：** 错`recorded_for`、伪历史新旧摘要、未知status、`verified_by=null`、不存在/错SHA/错基线/错输入的验证报告必须拒绝；合法未归因保留warning，已验证需对应证据。明确`--write`是初始化还是追加，既有历史不得默默丢弃。证据：`test_content_version.py`16例，含`test_a_wrong_recorded_for_is_refused`、`test_a_forged_history_digest_is_refused`、`test_a_history_entry_may_not_rewrite_the_selection`、`test_a_non_digest_is_refused`、`test_an_unknown_status_is_refused`、`test_a_verified_entry_needs_its_report`、`test_a_verified_entry_needs_a_matching_report`、`test_writing_appends_and_never_rewrites_the_selection`。
- [x] **版本GREEN：** 核选择时/当前摘要、reference ID和历史字段一致性。引用本轮派生差分：1263/1809行只变activation_sha256，inventory仅source_manifest一项变动、原始组不变；继续追溯生成原因与重生成一致性。形成带摘要的核验报告后才把对应历史标为verified，不自动重签选择快照。证据：`content_version.py --write`输出`2 drift record(s), appended 1 entry/entries`，随后`drift=[inventory,source_manifest,sun_droppers] errors=0 warnings=0`；归因报告`docs/audits/2026-11-17-task3-semantics.json`（schema/baseline/content/inputs/checks.complete）；`artifacts.json`的11条native行只有`sun_droppers.json`(b2ad2bcb→e82c7bcd)和`source_manifest.json`(6334e320→65616e29)变化，其余9条与原始组不变。
- [x] Run：相关单测→真实full1809入口/900dropper正例及协调交换反例→OBB全套；涉及schema/生成物时再跑artifact/header和C++信任回归。真实数据没变不能为消警重写inventory/header。证据：full `complete=True entries=1809 droppers=900 rebuilt==ledger=={860,546,236,167} errors=0`；协调交换仍被拒（`16a31836… is not a6ead735…`），表自签时才会`complete=true`；OBB全套`Ran 149 tests ... OK`(237.9s)、dev`Ran 49 ... OK`(34.6s)、`artifacts.py --check` 1832 files match、C++信任`7/7`(51.1s)。

### Task 4: 波次/来源切片与运行时入口归因

**Files:** `tools/obb/package_graph.py`、`wave_layouts.py`、`level_index.py`和对应测试；`content/native/{entrypoints,source_manifest,waves,level_requirements}.json`。

- [x] 显式scope与真实路径基本合同保留；可信入口字节锚本轮通过，不重写。
- [ ] **B1：** 比对候选入口的LevelDefinition、IntroNarrative、模块链、波次/卡组与当前测试档。静态frontyard_5为310阳光/4卡/12波且含BowlingBulbMinigame，不能仅凭标题把它与截图100阳光/5卡认定为同一输入的数据错误。
- [ ] 首选加载日志/已有调试信息；不足时用本地Craft Anything+Ghidra查该版启动/选关/覆盖调用路径，静态地址同时记录core SHA。必要的运行时参数取证只针对参考实例，不更改原实例数据；若需重启则先保存证据。
- [ ] 明确差异来自入口、脚本/core覆盖、档案阶段还是派生器；拿到加载身份前保留候选不定论。所选关的实际波次、太阳/卡组和事件必须有源绑定及独立画面/事件样本。
- [ ] 剩余2070边、8229动作/781别名按P03/P07分族处置，不将静态表输出等同业务实现。

### Task 5: 保留RTON格式门槛，推进真实档案语义

**Files:** `native/src/rton.*`、Android格式/预算测试、`native/src/save.*`、P10字段证据。

- [x] 基础RTON本轮6/6；2116文档第二解码器零差异保留基线日期，没重新独立解码。
- [ ] 解析器/输入变更时复核格式和预算。P10继续多次普通金币、进度/奖励/等级/模式、pbi/pli读写路径与恢复测试；3历史档通过和一次c变化不能授业务迁移资格，`migration_verified=false`保持。

### Task 6: 完整原版样板与声画校准

**Files:** `tools/dev/capture_reference.py`、场景context/输入与事件记录、`native/src/battle.*`、`contact.hpp`、`battle_screen.*`、PAM/音频资源消费和回放测试。

- [ ] **B1前置：** 原实例停用、克隆配置明确；记录更新控制方法及采样前后APK/OBB/core SHA。不能以断网导致服务失效来替代联网服务调查；离线/在线样本分别记条件。
- [ ] 在测试档上做从关卡开始前、导航/选卡（实际存在则记录）到开始战斗的连续录像和操作时间线；补失败/重试、暂停各项、实际跳过弹窗/取消、胜利/奖励、保存重启。真实动作会改变测试档，先备份并记录测试分支；不得清原玩家档。
- [ ] 画面100不能叫初始阳光；5台割草机不能变成6排需求。现有skip目录只算普通战斗截图，30钻石规则未确认。若原APK实际有付费跳过则按证据复刻，不擅自用普通版“投降”替代。
- [ ] 明确计时/随机/输入/帧率/屏幕缩放与音频采集方法，先定每项误差和依据，再对事件、阳光/卡组/冷却/几何/碰撞/输赢/奖励逐项对照。Android无声录屏不能通过音频验收。
- [ ] **B2：** 仅补所选切片必要的C++机制、演员、纹理/PAM/动作事件、中文字体/文案、音乐音效和菜单/暂停/结算真实流程。保留原版数据，不用占位或合成波次凑整关。
- [ ] 输出首份独立compared报告：版本/输入/档案、视频/事件/资源SHA、差异表、允许误差及逐项结论。没有闭合的项目保持open；完成后才把相应关卡状态从0推进。

### Task 7: 已过ZIP门槛只回归，Windows正式验收后移

**Files:** `tools/build_native_windows.ps1`、`tools/dev/test_zip_guard.py`、installer/native ISS、发行清单。

- [x] 缺失parent下junction、Zip祖先重叠两shell均拒绝；安全新parent接受。49工具测试含正式负例通过。本轮安全新ZIP2662项、包内EXE匹配旧构建且异cwd无参dummy帧通过。
- [ ] builder变化才重跑守卫/两shell与安全打包；危险目标只跑纯校验函数，不通过真实删除验证守卫。
- [ ] P14用同提交可追溯源码/数据/资源构建正式ZIP/Setup；当前Setup只是第十二轮保留物。干净Win10/11普通用户实际安装、中文空格路径、高DPI/多分辨率、互动和保存重启、升级修复/卸载保留档案、portable迁移及依赖许可全部验收。headless一帧不替代实际安装。

### Task 8: 真实存档故障根因

**Files:** `native/src/save.cpp`、save_failure/progress测试、需要时`tools/dev/run_with_dump.py`。

- [x] 锁只算防御措施，本轮没有新的故障因果证据。
- [ ] 再现AccessDenied/0xC0000409时先保留目标/临时文件、句柄/权限、匹配PDB栈、线程与首次日志；因果RED后最小修复并验证恢复/并发/未知字段和原档保留。没有复现继续open，不阻塞来源与原版样板独立工作。

## 首个样板之后到完整结束

按[81工作包](2026-11-12-complete-replica-execution-map.md)和[12类矩阵](../../handoff/windows-remaining-2026-11-16.md)逐条推进，不只重复首关：P06全部115模块及跨模块组合；P07可达植物/僵尸属性、技能、状态/等级/装扮/动画事件；P08全部场地/轨道/罐子/传送带/小游戏及特殊模式；P09各Boss阶段/攻击/几何；P10经济/长期进度/迁移；P11全部24产品流程；P12全部9服务的地址/协议/会话/成功失败和可用性证据。经核实无法接入的服务按用户批准明确标注，未调查不能写停服。

P13对1809入口和新增可达入口进行机制、流程、声画及长局/性能组合验收；实际无法进入的入口记录资格和证据，不静默删范围。P14最终交付Windows安装与便携包、重建说明、已知限制和全部验收索引。P00提交/私有输入交接贯穿每批，避免其他AI只clone到旧HEAD。

## 工具与信息前置

已有ADB platform tools、ProcDump、雷电隔离克隆、Craft Anything、Ghidra、MSVC/CMake/SDL和ISCC，不要求重装。还缺：可验证的更新控制、运行时入口/覆盖来源证据、从启动到结算/重启的受控连续样本和带音频样本、服务测试账号/网络响应与资格信息、干净Win10/11实际安装环境、真实存档故障因果记录。声画误差合同和全量身份/机制归因仍需项目工作产出，并非再下载工具即可解决。

每批只跑受影响回归及阶段退出验证，记录原始失败、修复和剩余差异；输入未变时明确标复核，不能按审核轮数累计完成度。
