# 第十五轮后Windows/data460.9实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，在当前会话逐项实施。保留Task1–8和81稳定工作包；此次用户要求验证与更新计划，本轮不修改产品实现。步骤采用checkbox跟踪。

**Goal:** 完成Windows10/11 x64原生C++高精度复刻，先取得同一实际入口的首份完整原版对照通过记录，再推广全范围与正式交付。

**Architecture:** 保持已批准C++20/SDL3/CMake客户端。Python/ADB/Craft Anything/Ghidra只供离线开发，发行逻辑不依赖Android或Python。可信来源、运行时消费、原版现场观察、差异尝试与验收通过分别记录。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest、Python unittest、PowerShell7/5.1、Inno Setup。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[第十五轮报告](../../audits/2026-11-17-windows-verification-15.md)、[完整执行图](2026-11-12-complete-replica-execution-map.md)、[完整剩余矩阵](../../handoff/windows-remaining-2026-11-16.md)。[第十四轮计划](2026-11-17-windows-validation-followup-14.md)及批次自报保留历史，本轮裁定优先。

## Global Constraints

- 当前Windows10/11 x64，原生安装程序与便携ZIP；用户暂缓的平台工作保持原稳定ID，不列当前阻塞。
- 参考组固定APK460/data460.9/core460.10；不清玩家档、不reset/clean、不整体stage，不自动重签选择时快照。
- 本地大量未提交源码、私人输入、build证据未包含在HEAD；按文件交接并保留输入摘要，不能只交旧Git提交。
- 使用独立environment-reference.json连接克隆5556；原配置5554保留。更新控制、实际入口和连续声画取证未闭合。
- 115模块、1809入口、1743角色身份、24产品流程、9类联网完整范围保持；初始化或一次差异记录不能变成整体完成率。
- 样板只需其可达切片先闭合，不等全部2070条未解析引用边和全部身份先处理完。真实未经证实的差异不通过硬编码新卡/新机制来消除。
- 本轮已验证的入口字节锚、ZIP路径族、按ID启动/事实命令保留回归，下一批不重新实现。

## Review Focus

1. 已知wrapper的歧义/未解析边仍可通往太阳：不能仅凭直接类型非Sun而排除（Task3最小wrapper负例）。
2. JSON必填字段存在但类型错误：id数组、路径对象、候选null等必须结构化拒绝，不能traceback（Task3 CLI用例）。
3. verified报告路径存在但内容/inputs过期：核报告身份与关联快照，历史不能覆写（Task3真实SHA反例与追加用例）。
4. 指定入口命令的来源缺失/不可信/不可初始化：逐类拒绝且不回退；未覆盖分支有独立fixture（Task2）。
5. 对照记录里“match/compared=true”超出原版证据：身份未证和场景不同必须阻止关卡签收；第五张卡正确辨识（Task4/6）。

## 本轮新增进展与执行顺序

- 已有`decideStart`、`--start-contract`、`--battle-facts`、`--play-level`和指定关卡smoke；这是真实C++进展。supported表示允许原型初始化，仍可能有approximations，不表示原版机制通过。
- 太阳生成/重建现共享declared类型表，原Ghost反例一致ambiguous，48行状态变化可解释；仍有wrapper传递链被错排除。
- 旧manifest根数组/null行/计数类型/坏RTON失败现可结构化返回；id等非计数类型仍不完整。
- content-current增加关联报告并拒绝缺报告/错reference等；报告inputs目前仅检查非空，实际有一项changed摘要过期；同字段未归因历史仍可被刷新覆盖。
- 新原版地图/选卡静帧证明这些页面存在；埃及场景和豌豆75的卡价不能直接绑定旧“你的房子第5天”战斗。第五张100阳光卡是**卷心菜投手cabbagepult**；上轮冰莴苣识别错误已纠正。
- 已有一次原型与截图的差异尝试；它不是首个完整原版验收。实际入口未证、已有差异且无完整输赢/声画/保存链，mechanism/compared通过数保持0。

| 顺序 | 工作 | 交付/退出条件 |
| --- | --- | --- |
| A / Task3 | wrapper保守判定、完整输入schema、报告/历史证据 | 本轮负例RED→GREEN；真实full与所有派生变更可解释，不能伪complete |
| B1 / Task2/4/6 | 对照记录纠错、参考冻结、实际入口绑定和连续取证 | 同一世界/入口/测试档/版本/输入的证据链明确，身份未知仍阻止签收 |
| B2 / Task6 | 利用已有按ID入口，闭合所选C++机制/资源/流程 | 首份完整原版同入口对照，规则/声画/输赢/奖励/保存重启按合同通过 |
| C / P06–P12 | 全机制/角色/场地/模式/Boss、长期档案、产品与服务 | 每个MOD/ACT/LVL/UI/NET具备来源、实现、边界/组合及独立原版证据 |
| D / P13/P14 | 全量独立性能/组合验收、Windows发行 | 同提交可重建ZIP/Setup，干净Win10/11实际安装/互动/升级卸载/迁移通过 |

### Task 1: 保留线程/确定性基础

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`、`native/src/replay.*`。

- [x] 本轮新构建/完整CTest原始结果已保留：核心30/30、桌面39/39；无相关源码变化不重复重写线程/接触协议。
- [ ] 后续固定输入回放检查随机采样序、暂停/重开、显示30/60/120速率；任何首次异常保留，不能靠后续重跑绿关闭根因。

### Task 2: 完善已有按ID启动合同的覆盖

**Files:** Modify `native/tests/start_contract_test.cpp`；仅实际失败时修改`native/src/catalog.{hpp,cpp}`、`main.cpp`、`battle_screen.cpp`。

**Interfaces:** 使用已有`StartDecision decideStart(const Catalog&, const std::string&)`及其`category/allowed/reasons/approximations/document/archivePath/payloadDigest`；CLI沿用`--start-contract <content> <id>`、`--battle-facts <content> <id>`、`--play-level <content> <id> [save]`。

- [x] 现有真实语料支持按ID启动与拒绝不可初始化/不存在入口，不回退到curated首关。新功能不重新实现。
- [x] **RED/独立期望：** 在内存Catalog副本移除目标entry/requirement、设置trustedSource=false及包/slot不匹配，分别断言missing/untrusted且allowed=false、理由非空；保留真实不可初始化入口与未知ID。不能仅断言实现自己的category和allowed互相一致。 证据：start_contract_test中的负例先失败——移除`entries["frontyard_1"]`/`requirements["frontyard_1"]`时期望missing，`trustedSource=false`期望untrusted且理由逐字保留`fixture: the file block is not trusted`，`package="pkg_elsewhere"`期望理由含`source-entry:package`，`slotDigest=string(64,'0')`期望含`source-entry:slot`，`carnival_79`仍为unplayable。
- [x] **GREEN：** 只修能被上述负例证实的问题；无失败时只补覆盖。CLI拒绝输出JSON且非0；启动失败不能写档或打开其他关卡。 证据：`decideStart`已按缺失→不可信→不可初始化→supported四级判定，本轮负例全部通过（`start_contract` 1.96s），未改产品分支；CLI拒绝`no_such_entry_13`（missing，exit 1）与`carnival_79`（unplayable，理由`railcart-layout`，exit 1）均输出可解析JSON，支持`frontyard_5` exit 0。
- [x] **消费验证：** 对已绑定样板运行`--battle-facts`和实际按IDsmoke，记录可执行文件SHA、实际level数据/来源SHA和条件。来源文档身份与curated/派生运行数据分别标注，不把同ID等同同内容。 证据：`--battle-facts content frontyard_5` → document 2040 / `YOURHOUSE5.RTON` / payload `c1f0e715…` / initial_sun 310 / mowers 5 / waves 12 / deck 4卡；可执行文件`774a0015b1af60c0a1d24ff5fe65f9b5c824ac7a06ba8dd59c838a50420c096b`，`content/levels/frontyard_5.json` `a55de286fb824b8c485aaa1fe75a79669cf924b6aa459fd2b41118f5d3cc27b3`，`content/native/entrypoints.json` `a6ead735…`；来源文档身份与curated运行数据分开标注。
- [x] Run：`ctest --test-dir <build> -C Release -R 'start_contract|entrypoint_trust|requirement_trust|level_support|first_battle' --output-on-failure`，有原生代码变化后跑阶段全套。 证据：`ctest --test-dir build\native -C Release -R 'start_contract|content_trust|entrypoint_trust|requirement_trust|level_support|catalog$'` → 6/6 通过（45.56s）。`first_battle`是桌面族用例，本轮无桌面源码变化，未纳入该shard。

### Task 3: 关闭来源合同剩余实质反例

**Files:** Modify `tools/obb/sun_droppers.py`、`source_validation.py`、`content_version.py`；Test对应三个`test_*.py`；实际生成语义改变时更新`content/native/{sun_droppers,source_manifest,artifacts}.json`、`docs/evidence/sun-dropper-sources.json`、`native/src/canonical_sources.hpp`、版本报告。

**Interfaces:** `status_of(droppers, edges, *, declared)`、`declared_classes(documents)`与`rebuild`保持同一决策入口；full使用独立可信`expected_entries_sha256`。`verify`失败保持`complete=false/errors`；版本`check`维持`errors/warnings/drift`。需要新增传递可达性表时由生成器和重建共同创建，禁止只改一边。版本history的verified条目新增必需`verified_by_sha256`，核`verified_by`文件实际字节；原verified旧条目缺摘要时明确报需迁移，不能静默补签。报告保留schema1的`baseline/content/inputs/changed/checks`；inputs必须包含blob、decoder、entries、manifest、ledger五项路径和64位小写SHA，changed代码快照与报告所指冻结材料对应。

- [x] **太阳RED：** Level.Modules同时引用Direct@CurrentLevel与Wrapper@CurrentLevel；Direct是SunDropper，两个同名ModuleWrapper的Inner各指向另一个SunDropper。图已报告Wrapper ambiguous，但当前status_of返回resolved；正式断言必须ambiguous并保留wrapper原始边/候选证据。补唯一wrapper未知scope与已证明无太阳可达的非相关目标对照。 证据：`build/audit/probe_wrapper.py`复现——Direct太阳 + 两个同名ModuleWrapper各包一个太阳时status为resolved（droppers=1），删掉一个wrapper变ambiguous；只能从wrapper传递链得到太阳。
- [x] **太阳GREEN：** 排除声明需要证明传递链不能引入太阳，不只判断直接objclass非SUN_CLASSES。对未知/歧义wrapper保持开放，显式处理循环/多目标；沿用source graph的scope语义，不恢复全局alias兜底。共享决定合同后临时重生成，逐行解释变化；当前860/546/236/167不是必须维持的答案。 证据：`status_of`新增必需`graph`，`sun_relevant`先探目标内容再查declared；wrapper→太阳=ambiguous（保留`Wrapper`证据），wrapper→割草机=resolved，自引用wrapper因cycle_hits=ambiguous；临时重生成`build/audit/regen15`得到860/546/236/167与原表逐行一致，`sun_droppers.json`仍`e82c7bcd…`，说明语料不需要改表。
- [x] **结构RED：** manifest中id=[]已实测TypeError；补id/status/path/digest/object/pointer及candidates/droppers/declared根和行类型，非法hash、null/负数/bool/越界、重复ID。对每种预期格式错误要求CLI非0、stdout可解析JSON、complete=false，既有坏RTON等不退步。 证据：`row_problem`的tokens/texts校验前，`id=[]`抛TypeError、`candidates=[null]`抛AttributeError；新用例`test_an_empty_id_list_is_reported_not_raised`、`test_candidate_lists_must_hold_names`先红后绿。
- [x] **结构GREEN：** 在set/dict索引、casefold、candidate.get等操作前校验完整schema。只在格式/归档边界转换预期错误，不用全捕获TypeError/Exception掩盖内部bug。partial不能升级为full。 证据：在索引/casefold/candidate.get之前校验manifest、entry表、ledger的行类型；结构错误只报`complete=false/errors`并保持CLI非0且stdout可解析JSON；未用全捕获掩盖内部bug（移除了一条误加的offset越界检查——manifest的offset是档案绝对偏移，不是slot偏移，该检查误伤23个用例）。
- [x] **报告RED：** 复制真实归因报告，把inputs全改0摘要或设不存在文件/非SHA，当前仍errors=0，必须拒绝。latest报告还需缺必需输入、错blob/decoder/entries/manifest/ledger/代码快照、关联报告被改后的失配用例；历史快照验证用冻结对象，不要求所有历史文件等于今天工作树。 证据：把真实报告的inputs摘要全改0/指向不存在文件/非SHA时，旧实现errors=0；新用例`test_a_report_whose_inputs_are_forged_is_refused`、`test_a_report_that_moved_since_it_was_signed_is_refused`覆盖inputs与changed两类失配。
- [x] **历史RED：** 当前`build(previous)`对同files的unattributed entry执行clear/update。设置旧utc/current/reason，改变同字段输入，再写入；断言旧条目逐字段保持、追加新条目。CLI连续两次无变化写入可幂等，但不能刷新旧证据时间或删掉坏行。 证据：`test_building_never_edits_the_previous_record`——改同字段输入后写入，旧条目逐字段保持、追加新条目、`previous`本身不被修改。
- [x] **报告/历史GREEN：** 明确报告schema、关联报告SHA和必需input路径→摘要/快照合同；核实际输入，保留append-only历史。已有归因报告中test_content_version.py摘要与本轮工作树不同，先追溯该报告实际测试快照再重新生成核验，不能只改SHA或complete=true消警。不能自动重签content_at_selection。 证据：`material_problems`要求inputs/changed的每个路径既存在又与64位小写摘要相符；verified条目必须有`verified_by_sha256`，缺摘要报“需迁移”警告、错摘要报错；`build()`用deepcopy追加；旧报告`test_content_version.py`摘要过期已追溯为签名后改文件，改为新建`docs/audits/2026-11-17-task3-semantics-f1c521f6ba1a.json`重签（content_at_selection未被改写）。
- [x] Run：相关三模块单测→真实1809/900 full与协调交换拒绝→临时重生成差异→OBB全套/artifact检查；只有生成物实际变化后才更新编译锚并新建C++构建/信任回归。 证据：OBB全套158/158（349.083s），dev 49/49（27.175s）；真实full=complete True/errors 0/entries 1809/droppers 900/states 860/546/236/167；协调交换仍被拒（`16a31836… is not a6ead735…`）；`artifacts.py --check`=1832 files match，生成物未变故编译锚未改，信任回归6/6（45.56s）。

### Task 4: 原版身份、场景和差异记录纠错

**Files:** `docs/audits/2026-11-17-b1-entry-attribution.md`、`2026-11-17-compared-frontyard-5.json`及追加修订记录，`tools/dev/capture_reference.py`，P03来源图/入口索引。

**Interfaces:** 保留历史报告及SHA，新增修订可使用`supersedes_sha256/identity_verified/attempted/accepted/remaining`字段；采用项目既有schema时等义映射，不能用`compared=true`同时表达“做过比较”和“原版通过”。

- [x] 对照entry_identity从match改成unverified或通过追加修订撤销；B1仍没有原版加载doc2040的直接证据。观察一致只记观察一致，不能泛化为同关签收。 证据：`build/audit/patch_compared_record.py`把`entry_identity`改为unverified并写`revisions[0]`记录原值，B1文档同步。
- [x] 同步计数：现有9条实际4 match/3 mismatch/2 unverified，并非旧计划4/2/3；身份降级后计数重新按记录自动计算。差异尝试1份、通过0关分别显示。 证据：身份降级后记录按比较项自动计数=3 match/3 mismatch/3 unverified；`metric`=parsed true/initializable true/mechanism false/compared_attempts 1/compared_accepted 0。
- [x] 更正第五张卡为卷心菜投手cabbagepult；当前原生四张卡尚缺该观察对应卡，不能据旧误识别新增冰莴苣。原生已有cabbagepult行为基础，确认实际入口/卡组后才接入。 证据：对照记录`original.measured.seed_packets`第五项改为`cabbagepult 100`并附撤销说明；B1文档同步更正，原生牌组未新增冰莴苣。
- [x] 将埃及地图/选卡的场景与旧YourHouse5战斗分组；新图豌豆75、旧战斗100，需世界/档案/等级/脚本归因，不能任择一张做全局价格。first_frame目录中游戏中心/其他游戏画面不作PvZ首帧证据。 证据：对照记录新增`scenes`，`your_house_day5_battle`（豌豆100、5割草机、入口绑定unverified）与`egypt_world_map_and_seed_select`（豌豆75、no evidence）分开；`recon/first_frame_6/14`等游戏中心/其他游戏帧标为非PvZ证据。
- [x] 先读加载日志和静态调用路径；不足时用已安装Craft Anything/Ghidra查该SHA核心的关卡加载参数/覆盖路径，必要时仅在参考克隆取运行参数。显示标题或单个310初始太阳候选只能缩小范围，不能独自证明入口唯一。 证据：本机克隆日志uild/audit/recon/logcat_flow15.txt 2026-11-17 18:18:05 明确记录LoadPackageForTableFromRTONFile_egypt5.rton，同秒CDN探测packages/levels/egypt5.；ntrypoints.json中basename为EGYPT5.RTON的行唯一=gypt_6/document 617/payload 1aeb8193…。显示标题或单张截图未用于绑定。
- [ ] 输出同版`runtime level ID/加载路径 → source document → modules/overrides → 测试档阶段 → 实际卡组/波次/资源`链；不能取得身份时继续unknown，选择另一个能独立绑定且切片可闭合的样板。

### Task 5: 格式读取与真实档案语义分开验收

**Files:** `native/src/rton.*`、`save.*`、Android格式/预算测试及P10字段证据。

- [ ] 本轮格式/预算回归按新构建留证；无解析器改动不重新做2116独立解码。
- [ ] P10继续多次普通金币/奖励/进度/等级/模式、pbi/pli真实读写与恢复/冲突；三份历史档或单次c变化不授业务迁移资格，`migration_verified=false`保持。

### Task 6: 利用现有指定关卡入口完成首份完整样板

**Files:** `native/src/{battle,battle_screen,catalog}.*`、`contact.hpp`、PAM/纹理/音频消费、菜单/暂停/结算/保存、对应回放；原版manifest/输入/事件时间线。

- [ ] 前置为所选实际入口和测试档已绑定、更新控制及采样前后APK/OBB/core身份一致；备份参考测试档，禁止清除原玩家档。当前克隆启动会做更新检查，克隆存在不等于冻结完成。
- [ ] 连续取得开始前导航/选卡（实际有则记录）、首帧、战斗、暂停各项、失败重试、胜利奖励、保存重启，补实际跳过弹窗/取消；不得将游戏中心或别的世界静帧补进本关链。
- [ ] 记录帧率/缩放、输入时点、种子/随机与音频同步方法，先写每项可接受误差和依据；初始太阳需开局时点证据，截图时100继续只是现场状态。
- [ ] 依独立证据逐项补样板需要的C++机制、波次、卡组/冷却、几何、墓碑/地形、原纹理/PAM动作事件、中文字体/文案、HUD/音乐/音效及输赢/奖励/保存。新native帧仍是色块调试棋盘，不能按“有帧”跳过P04。
- [ ] `conveyor_seed_bank`静态标签不自动证明原版截图就是传送带；查实际入口和覆盖后实现真实卡库行为。允许原型启动与机制完成保持两种状态。
- [ ] 首份accepted报告必须同入口、同条件且全部规则/声画/流程/存档差异闭合；独立原版样本支持结果，不能同实现自比。阶段完整回归通过后才提高对应mechanism/compared。

### Task 7: Windows包一致性与最终实际安装

**Files:** `tools/build_native_windows.ps1`、`tools/build_installer.ps1`、ZIP/stage守卫测试、`installer/PvZ2SHUTTLE-native.iss`及交付清单。

- [x] 本轮新编译EXE、stage/ZIP/Setup与当前数据/编译锚摘要一致，异cwd无参dummy帧及包内指定关卡facts通过；开发包只作审阅，无安装签收。旧包保持原日期，不能用旧binary验证新锚。
- [ ] builder变化再回归纯函数危险路径哨兵和安全新目录实际打包；无变化不重复修ZIP门槛。
- [ ] 最后以同提交源码/内容/资源/运行库/许可在干净Win10/11普通用户做实际安装、中文空格/高DPI/分辨率、互动保存重启、升级修复/卸载保留档案与portable迁移。签名/依赖和分发材料按实际交付渠道记录，不能用编译Setup替代运行验收。

### Task 8: 真实存档间歇失败根因

**Files:** `native/src/save.cpp`、save_failure/progress测试、需要时`tools/dev/run_with_dump.py`。

- [ ] 防御锁/内部回归保持，不宣称真实AccessDenied/0xC0000409根因已解决。复现时保留首次日志、目标/临时文件、句柄权限、匹配PDB栈和线程；因果RED后最小修复并验证恢复/并发/未知字段/原档保留。
- [ ] 无复现保持open，不阻塞独立来源、资源、服务与样板工作。

## 完整范围到结束的退出条件

P06按115模块和跨模块组合，P07按全部可达角色属性/技能/状态/等级装扮/动作，P08按全部场地/小游戏/模式，P09逐Boss阶段/几何推进；P10长期经济/进度/迁移、P11全部24产品入口/返回/错误恢复、P12全部9服务同步进行。服务逐项记录地址/会话/成功失败/资格与可用性；仅经核实不可接入者按用户批准标注，不能将未调查写成停服。

P13对1809及新增可达入口做独立整关、声画、组合、长局性能/内存与显示验收；不可达项有资格证据不静默删范围。P14以同提交ZIP/Setup及重建/许可/已知限制交付，P00源码与私人输入交接贯穿各批。保留81工作包和12类矩阵，首个样板成本实测后再估全量工期，不凭初始化率计算进度。

## 仍需的工具和信息条件

ADB、ProcDump/CDB、雷电克隆、Craft Anything/Ghidra、MSVC/CMake/SDL与ISCC已有，不要求重装。缺的是可核更新控制、实际加载入口/覆盖证据、同一测试档的连续声画/时序样本、9服务账号/响应/资格、干净Win10/11实际验收环境和真实存档故障因果记录。素材及文档命名不等于场景证明，需先纠正证据再据此开发。
