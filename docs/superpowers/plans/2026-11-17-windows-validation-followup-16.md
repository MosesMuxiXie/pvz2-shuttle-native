# 第十六轮后Windows/data460.9实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans。沿用用户选择的当前会话实施；保留Task1–8及81个稳定工作包。此次用户请求验证与规划，本轮没有修改产品实现。

**Goal:** 完成Windows10/11 x64原生C++复刻，先取得一个已绑定原版加载入口的完整样板，再推广全部范围并完成实际发行验收。

**Architecture:** C++20/SDL3/CMake保持。开发辅助Python/ADB/Craft Anything/Ghidra不进入发行逻辑。来源证明、实际加载的表名、实际消费字节、现场行为与验收通过分开记录。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest、Python unittest、PowerShell7/5.1、Inno Setup。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[第十六轮报告](../../audits/2026-11-17-windows-verification-16.md)、[第十五轮详细计划](2026-11-17-windows-validation-followup-15.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)、[完整未完矩阵](../../handoff/windows-remaining-2026-11-16.md)。本计划是现有方案的验证后修订，不重新选引擎或缩减范围。

## Global Constraints

- 当前仅Windows10/11 x64，安装程序和便携ZIP。用户暂缓平台保留原ID，不是当前阻塞。
- 原始组合APK460/data460.9/core460.10固定。保留原玩家档，不reset/clean、不整体stage、不通过重签选择快照消除差异。
- 源码和私人证据大量未提交；HEAD仍abcca37。交接当前源码、摘要、私有输入及证据清单，不能只交Git HEAD。
- 本轮原生产品源码/数据/编译锚未变；只重编译start_contract_test。新跑核心定向8/8、桌面定向3/3、OBB158/158、dev49/49、RTON6/6；全量C++30/39及ZIP/Setup编译保留第十五轮日期，不伪记新构建。
- 克隆5556本轮未连接，ready=false；这是设备状态，不是已证归档损坏。恢复采样前核身份，不能沿用旧ready=true。只用独立environment-reference.json，不覆盖原5554配置。
- 115模块、1809入口、1743身份、24流程、9服务、81工作包/80当前适用项保持。parsed1809/initializable1797/mechanism0/compared0不是完成百分比。
- 来源工具剩余修复与P01/P04/P05独立推进；只要求样板切片闭合，不能等待2070条引用边及全部身份完成，也不能将无关格式探针变成所有取证的前置。

## Review Focus

1. 两层歧义/未知scope包装链：所有候选的传递关系未排除太阳前保持unknown/ambiguous，不能仅修一层（Task3A）。
2. 真实manifest候选对象与ledger字段：校验生产schema，而非测试新增的无消费者字段（Task3B）。
3. 报告缺必需输入与合法历史演进：最新核活跃材料、历史核冻结材料，报告自身SHA保持（Task3C）。
4. A→B→A及非法历史行：回滚仍追加测量，坏行不得被清洗，无变化连续写入才幂等（Task3D）。
5. 已加载egypt5.rton不等于已进入战斗：空卡槽/按钮状态、同档同场景、实际消费和连续流程须独立取证（Task4/6）。

## 本轮修订后的优先次序

| 批次 | 工作 | 退出条件 |
| --- | --- | --- |
| A / Task3A–D | 把剩余语义/schema/报告历史反例转正式测试并修复 | 本轮具体反例GREEN，真实full正例/协调反例继续通过，当前生成物变化有解释 |
| B1 / Task4/6 | 恢复参考克隆，优先验证egypt_6的选卡→开战条件 | 版本/档案备份、选卡数量/按钮启用状态、加载事件与首帧可追踪 |
| B2 / Task2/6 | 利用已有按ID入口闭合所选C++样板 | 同一入口和条件下机制、声画、输赢/奖励/保存重启完整对照通过 |
| C / P06–P12 | 全机制/角色/场地/模式/Boss、长期档案/流程/服务 | 每项来源、实现、边界/组合及独立原版证据闭合 |
| D / P13/P14 | 全量组合/性能/声画与Windows正式交付 | 同提交可重建ZIP/Setup，干净Win10/11实际安装/互动/升级卸载/迁移通过 |

### Task 1: 保留确定性与线程基础

**Files:** `native/tests/support/thread_group.hpp`、线程/进度/回放测试及`native/src/replay.*`。

- [x] 产品字节未变，本轮保留第十五轮30/39全量证据；没有重复完整构建或重写协议。
- [ ] 相关实现变化才复测线程/存档失败/回放；P05固定输入下补暂停/重开、30/60/120显示速率、随机采样与首次异常证据。旧后续通过不能代替故障根因。

### Task 2: 保留已实现的按ID入口与新负例

**Files:** `native/tests/start_contract_test.cpp`、`native/src/{catalog,main,battle_screen}.*`。

**Interfaces:** 保留`decideStart(const Catalog&, const std::string&)`及`--start-contract/--battle-facts/--play-level/--play-level-smoke`；分类仍missing/untrusted/unplayable/supported，allowed不等于mechanism。

- [x] 新增缺entry/requirement、trustedSource=false、包/slot错配负fixture已重编译执行；对应覆盖项不再列为待开发。
- [x] 既有指定关卡路由、缺失/不可初始化拒绝、事实输出继续可用，无需重建新注册表或默认入口。
- [ ] 对实际样板记录EXE/运行数据/入口表/来源SHA及approximations；curated/派生数据和原版加载字节分别标注。
- [ ] 原生接口/行为变化时运行`ctest --test-dir <build> -C Release -R 'start_contract|entrypoint_trust|requirement_trust|level_support|first_battle' --output-on-failure`，阶段退出再新构建/全套；无变化不反复编译。

### Task 3: 完成剩余来源合同

**Files:** `tools/obb/{sun_droppers,source_validation,content_version}.py`及对应`test_*.py`；需要时更新来源表、ledger、artifact/header和追加归因报告。

**Interfaces:** `status_of(droppers, edges, *, declared, graph)`、`rebuild`共享决策；`verify(..., expected_entries_sha256=...)`保持独立pin与`complete/errors`。版本`build/check`返回形状不变，verified_by_sha256绑定报告原字节。

**3A：完整递归关系，修真实根因。**

- [x] 单层同名wrapper、无关mower、循环，以及原未声明Ghost有实际修复；不重新实现这些子项。
- [x] **RED：** Direct太阳+歧义Outer→歧义Inner→Hidden太阳，当前resolved，必须ambiguous且保留原始边。再测未知scope Wrapper且档案声明内容可达太阳；保留已证无太阳传递链的正例。测试都使用真实PackageGraph而不是手写期望边。
- [x] **GREEN：** 已解析与歧义内边都考察全部targets，递归中途不能退回仅直接类型判断；没有targets时保守处理未知，不能用类型表证明未遍历wrapper无太阳。显式循环/共享子图，保留scope和候选证据；生成/重建调用同一实现。
- [x] 临时重生成，对每行变化说明原因；当前860/546/236/167只是现有结果，不能为维持条数跳过正确修复。
  - 证据（2026-11-17）：`test_an_unknown_scope_wrapper_is_judged_by_its_declarations` 先失败 `'resolved' != 'ambiguous'`；GREEN 后 `Ran 33 tests ... OK`。`carries_sun_anyway` 通过 `object_carries_sun(..., speculative=True)` 检查别名声明，speculative 结果不写 memo、不计 `cycle_hits`，且仅对 `ModuleWrapper` 声明下钻；`build/audit/regen16/` 重生成 860/546/236/167、与已发布表 0 行不同；未加 wrapper 限制的第一次尝试移动 11 行（Wave* 别名回走到本关 dropper），已判为自引用并撤回。两条更早构造（歧义 Outer、resolved Outer+歧义 Inner）当时即为 green，保留为正例。

**3B：按实际生产表校验，不再修错字段。**

- [x] id=[]已结构化拒绝；这不代表id非空列表或真实候选对象已通过schema。
- [x] **RED：** manifest.id=['level']、manifest.candidates=[null]、candidate.pointer=[]、ledger.status=[]分别要求CLI非0、stdout有效JSON、complete=false，不是Type/AttributeError。覆盖真实ledger.droppers/declared，不能仅给ledger添加candidates列表测试后称manifest修好。
  - 证据（2026-11-17）：四例 `Ran 37 tests ... FAILED (errors=4)`，异常为 `TypeError: unhashable type: 'list'`（ledger 状态统计）与 `AttributeError: 'NoneType' object has no attribute 'get'`（candidate 读取）；每例都跑 `verify()` 与 CLI 两条路径，CLI 断言非0、stdout 可解析、`complete=false`（`TamperCase.cli`）。
- [x] **GREEN：** manifest/entry/ledger的id均要求非空单字符串；candidates为对象数组，校验document/object非负整数、pointer为可解析字符串及值/类型字段；ledger按真实droppers/declared/status合同校验。在set/索引/casefold/split/get前拒绝错误形状；不全吞编程异常。
  - 证据（2026-11-17）：`row_problem(..., names=())` 要求单名；`POINTER`/`pointer_problem`/`candidate_problem`/`dropper_problem`/`declared_problem` 在 decoder、状态统计与比较之前逐行校验；manifest 的 `candidates` 按行先验再解码。
- [x] 保留旧根/null行/计数/坏RTON与partial不升级完整的回归。
  - 证据（2026-11-17）：`test_a_manifest_root_array_is_reported_not_raised`、`test_a_null_manifest_row_is_reported_not_raised`、`test_a_wrong_typed_slot_length_is_reported_not_raised`、`test_a_null_ledger_row_is_reported_not_raised`、`test_a_truncated_archive_stream_is_reported_not_raised`、`test_corrupt_compression_is_reported_not_raised`、`test_partial_mode_says_it_is_not_complete` 仍在同一文件内并通过。

**3C：最新报告与历史快照各核其材料。**

- [x] 点名文件的真实SHA、关联报告原字节SHA、错误reference/selection等已有修复。现有f1c521…报告inputs与changed逐项匹配本轮输入，不继续称该报告过期。
- [x] **RED：** 报告只剩正确entrypoints一个inputs、报告SHA正确时当前仍verified，必须拒绝缺blob/decoder/manifest/ledger。测试逐一缺必需项与五项正确正例。
  - 证据（2026-11-17）：`test_a_report_must_record_every_input` 在实现前失败（只剩正确 entrypoints 输入仍被接受）；GREEN 后按角色名报出缺失项。
- [x] **RED：** 全部五项正确的reportA先通过；随后source_manifest合法更新并签reportB，A报告原字节未变。历史A应按其冻结输入核验，而当前实现拿今天source_manifest误报A错摘要。
  - 证据（2026-11-17）：`test_a_historical_report_is_checked_against_its_snapshot` 在实现前失败（旧报告被拿今天的 manifest 摘要判错）；GREEN 后同一用例断言 `errors == []`。
- [x] **GREEN：** 强制五项逻辑输入（blob、decoder、entrypoints、source_manifest、ledger）集合，64位小写SHA及可读取材料；最新报告核活跃树。历史报告保留原逻辑路径，用报告的`input_snapshots`映射到不可变副本并逐项核SHA；不得把旧逻辑路径直接指向今天的可变表，也不得跳过旧输入验证。报告schema需升级时显式迁移，不能静默重签旧报告。
  - 证据（2026-11-17）：`REQUIRED_INPUTS` 五角色必填；`snapshot_problems` 只核冻结副本，缺映射或缺副本是迁移警告、副本摘要不符是错误；`build/audit/sign_task3c.py` 把五项输入复制到 `docs/evidence/snapshots/2026-11-17-task3c/` 并写出 `docs/audits/2026-11-17-task3-semantics-d53c3cab4689.json`。首次签署曾就地改写第15轮条目，已恢复 `f1c521f6ba1a` 并改为追加签名。记录现有3条历史、`errors 0`，第15轮报告保留“需迁移”警告。
- [x] 报告自身SHA继续拒绝追加换行；旧verified缺SHA保持“需迁移”而不得成为无警告验收证明。修改前保存原报告、记录字节和SHA，追加新证据，不覆盖旧签名输入。
  - 证据（2026-11-17）：`test_a_report_that_moved_since_it_was_signed_is_refused`、`test_an_old_verified_entry_asks_to_be_migrated` 仍通过；新报告按自身SHA命名，旧报告 `docs/audits/2026-11-17-task3-semantics-f1c521f6ba1a.json` 字节未改。

**3D：回滚可记录，坏历史不可丢。**

- [x] 普通A→B追加及previous不被修改已修复。
- [x] **RED：** A→B→A必须历史长度1/2/3且check通过，连续无变化A→A保持长度。previous.history含null时写入应明确拒绝并保持原文件字节，不能从3行静默变2行。
  - 证据（2026-11-17）：`test_history_is_append_only_through_a_return_to_an_earlier_state` 先失败 `2 != 3`；`test_a_null_history_row_stops_the_write` 先失败（null 行被静默丢弃且文件被重写）。
- [x] **GREEN：** 仅和“当前每字段最新历史”比较幂等性，不对全历史any去重；保留坏行用于报错或写入前校验拒绝，不能过滤清洗证据。build不修改调用者对象，write失败不覆盖原记录。
  - 证据（2026-11-17）：`build()` 在写入前拒绝非列表 history 与任何非对象行（`ValueError`），幂等只与同一文件集的最新条目比较；`write_record` 因此先抛出、原文件字节不变，`test_building_never_edits_the_previous_record` 继续通过。
- [x] Run：相关三模块单测→真实1809入口/900dropper full和三文件协调修改拒绝→临时生成差异→OBB全套。生成物实际改变才更新artifact/header及重建C++信任回归，数据没变不重签锚。
  - 证据（2026-11-17）：`test_sun_droppers.py` 33 例、`test_source_validation.py` 37 例（1922.489s）、`test_content_version.py` 24 例全部 OK；真实 full 校验 `complete true`、1809 entries/1809 slots/1809 payloads/900 droppers、`rebuilt_states == ledger_states == {860,546,236,167}`；三文件协调修改由 `test_a_coordinated_swap_is_refused` 覆盖并通过；临时重生成 `build/audit/regen16/` 与已发布表 0 行不同；OBB 全套 `Ran 169 tests in 1105.551s ... OK`；`artifacts.py --check` 1832 match、C++ 信任子集 6/6，生成物未变故未重建、未重签锚。

### Task 4: 收紧原版加载身份和差异记录

**Files:** B1入口文档、`2026-11-17-compared-frontyard-5.json`、原版log/manifest、入口表与原始关卡文档。

- [x] YourHouse5记录已改identity=unverified、3 match/3 mismatch/3 unverified，尝试1/通过0；卡片为卷心菜投手、埃及与房子场景分开。不要再把已纠正的旧标签列为待修。
- [x] 18:18:05日志明确加载egypt5.rton；归档basename唯一对应egypt_6/doc617。保留该“表名/候选归属”进展，不再称所有运行入口都完全未知。
- [ ] 这未证明加载payload字节与归档一模一样，也未证明进入战斗：记录CDN覆盖/归档fallback/core覆写、加载参数与实际模块/卡库。日志里CDN文件不存在是路径探测，不当作成功下载或精确payload SHA证明。
- [ ] 优先审阅egypt_6原始LevelDefinition、SeedBank/Stage/波次/轨道及覆盖链；选卡列表与预设deck不是同一字段，豌豆75对100先归因档案等级/升级/脚本，不直接判全局经济错或修改植物表。
- [ ] 对照修订先保存旧JSON原字节和SHA；revisions只是语义修订索引，不声称它等同不可变原文快照。

### Task 5: 真实档案业务与格式分开验收

**Files:** `native/src/rton.*`、`save.*`、P10字段证据和Android测试。

- [x] 本轮RTON基础6/6；输入/解析器没变，不重复2116文档第二解码器全量核对。
- [ ] P10继续多次金币/奖励/等级/模式/pbi/pli读写与恢复/冲突；3份历史档及一次c变化不是业务迁移签收，migration_verified=false保持。

### Task 6: 从正确选卡条件推进首份完整样板

**Files:** `tools/dev/capture_reference.py`、克隆配置/测试档备份、原始输入/时间线；`native/src/{battle,battle_screen,catalog}.*`、PAM/纹理/音频、回放和流程。

- [ ] **恢复参考：** 使用reference配置恢复实例1/5556连接，核APK/OBB/core；备份测试档并记录更新控制、采样前后身份。当前offline不改成ready，不清原玩家档或覆盖默认5554配置。
- [ ] **先验操作条件：** pick_start2图有5张已选且仍有空卡槽；原生候选seed_bank=6。先核原版槽位总数/必选数与按钮enabled条件，在备份测试档选满所需的已解锁卡再试一次。它是待验证假设，不先宣布按钮坏了或另有神秘开始控件；不购买/解锁付费卡。
- [ ] 如果条件满足仍不能开始，检查可访问性/控件树或已有输入命中日志；再用Craft Anything/Ghidra定位该core SHA的选卡完成检查及按钮handler。一次受控假设一次操作，保留前后和事件，不重复盲点/返回。
- [ ] 取得同入口开始前→首帧→战斗→暂停/失败重试→胜利/奖励→保存重启的连续样本，记录随机/输入时点/显示缩放与音频同步。20帧选卡页面不是完整开战链；初始阳光须开局时点。
- [ ] 用已有按ID通道，只补所选切片必要的真实C++规则/卡组/冷却/几何、墓碑/场地、PAM事件/特效/中文/音效音乐与流程。允许初始化伴随approximations，不授机制通过。
- [ ] egypt_6若需要轨道等切片，先评估源绑定和工作量；若不适合作首样板，选另一个可命名加载且切片可闭合的入口，不回到仅凭YourHouse5标题推定身份。
- [ ] 独立原版同条件逐项规则/声画/输赢/奖励/保存报告差异闭合后才提高mechanism/compared；未闭合保持unknown/mismatch。P04资源开发和原版取证可与Task3修复独立推进。

### Task 7: Windows包与实际发行

**Files:** Windows builder/installer脚本、守卫测试、ISS及交付清单。

- [x] 本轮重核第十五轮ZIP/Setup/EXE摘要及无参dummy帧；无新产品字节，不重复造包。未执行Setup或实际互动。
- [ ] 产品/数据/编译锚改变时重建同提交包；builder变化才重复危险路径纯函数哨兵与安全实际打包，已过ZIP合同不重写。
- [ ] P14最后完成干净Win10/11普通用户安装、中文路径/高DPI/多分辨率、互动保存重启、升级修复/卸载保留档案与portable迁移，并交付源码/内容/许可/依赖/包摘要和重建说明。

### Task 8: 真实存档失败因果

**Files:** `native/src/save.cpp`、save_failure/progress测试、需要时dump辅助。

- [ ] 防御锁和内部回归保留；真实AccessDenied/0xC0000409仍无新根因证据。复现先保存首次日志、目标/临时文件、句柄/权限、匹配PDB和线程；因果RED后最小修复并验证恢复/并发/未知字段/原档保留。
- [ ] 未复现保持open，不阻塞独立来源、资源、参考和服务工作。

## 首个样板到最终结束

完整执行图继续适用：P06全部115模块及组合；P07全部可达演员属性/技能/状态/等级/动作；P08全部场地/小游戏/模式；P09逐Boss阶段；P10长期经济/进度/迁移；P11全部24流程；P12全部9服务的地址、会话、成功/失败、资格和可用性。经核实不可接入者按用户批准标注，未调查不能写停服。P13覆盖1809及新增可达入口的独立整关、声画、长局性能/内存/显示与组合，P14完成Windows发行，P00可重建交接贯穿每批。

ADB、ProcDump/CDB、雷电、Craft Anything/Ghidra、MSVC/CMake/SDL和ISCC已具备。当前缺参考实例在线、更新控制、加载字节/覆盖链、同档连续声画与时序、服务账号/响应/资格、干净Win10/11和真实存档故障因果材料；不重复下载工具。每批只跑受影响回归与阶段退出检查；本轮既已找到开战条件的可检验假设，下一实施批次直接验证该假设并推进样板，不以再次审核作为实施任务。
