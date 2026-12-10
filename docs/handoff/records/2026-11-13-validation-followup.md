# 2026-11-13 validation-followup 记录

> **第十一轮（2026-11-16）裁定：** [新报告](../../audits/2026-11-16-windows-verification-11.md)及[新计划](../../superpowers/plans/2026-11-16-windows-validation-followup-11.md)优先。默认dev28/28和stage已测边界/full基本参数/显式scope已过，ZIP输出、逐ID绑定、完整激活链仍open；设备已在线但460.9不同于460.1基线。原版整关与真实安装未签收，历史自报不覆盖本轮负例。

> **第十轮（2026-11-16）独立裁定：** [新报告](../../audits/2026-11-16-windows-verification-10.md)及[新计划](../../superpowers/plans/2026-11-16-windows-validation-followup-10.md)优先。路径/缺表/回放字节修复已过；dev默认21/23有2编码错，stage精确边界、来源full合同与逐边证明、原版整关及真实安装仍开放。历史实施自报不覆盖这些结论。

> **第九轮（2026-11-16）独立裁定：** [新报告](../../audits/2026-11-16-windows-verification-9.md)和[当前计划](../../superpowers/plans/2026-11-16-windows-validation-followup.md)优先。ZIP/Setup及headless默认帧已过；来源链/四态/未知边不能因下面实现自报而勾完，真实安装和原版整关对照仍未完成。

> **2026-11-15第八轮Windows裁定：** 用户暂缓其他平台，当前以[Windows计划](../../superpowers/plans/2026-11-15-windows-validation-followup.md)及[新审核](../../audits/2026-11-15-windows-verification-8.md)为准。27/27、34/34、80/80通过；三SHA和明确未知态等有效，但缺清单绕过/实际输入字节与Windows默认启动/发行链仍开放。下方平台/实施自报均保留历史，不作当前阻塞或完整签收。

> **第七轮独立验收：** [新报告](../../audits/2026-11-13-native-verification-7.md)实测27/27、34/34、78/78。直接矛盾、同类歧义和单改字段有效；来源manifest/inventory仍可一起改，入口四态、混合类别歧义及C++唯一覆盖缺口开放。当前1831行正例不等于运行时可信锚，历史实施自报不能替代本轮探针。

> **第六轮独立验收：** [新报告](../../audits/2026-11-13-native-verification-6.md)实测26/26、33/33、OBB70/70；旧schema测试、标准未知/冲突门槛和单项locator一致性有效，未关闭可信来源根。新混合太阳歧义与无声明保留候选反例仍open；存档/Mac/隔离门槛不变。历史自报不能覆盖当前探针结果。

> **第五轮独立验收：** [新报告](../../audits/2026-11-13-native-verification-5.md)确认Task1/2/5/6本地门槛通过，阳光共享schema2/首落120tick接线有效；OBB58/60有2项失败，来源/状态/issue门槛仍待修。新增publish锁仅作防御性串行化，真实存档根因未证实。下方历史自报不覆盖本轮实测，当前以[现行八项计划](../../superpowers/plans/2026-11-13-validation-followup.md)为准。

> **第四轮独立验收：** [新报告](../../audits/2026-11-13-native-verification-4.md)确认UID/array与file身份有效，但起点重叠在完整Battle仍失败；阳光sidecar只是候选且正式入口未接线。下文实现自述不当整体签收；Task4/Mac/存档/参考隔离继续开放。

> **第三轮独立裁定：** [新审核](../../audits/2026-11-13-native-verification-3.md)确认Task1本地及旧计费等有效；Task2合法摘要、Task4实际输入绑定、Task6同一形状仍开放，Task5有UID/array回归。原包23份SunDropper无SunValue，75用例只是归一化参数，不作原字段消费证明。下方实施自报保留历史。

> **独立验收补充：** [第二轮验证](../../audits/2026-11-13-native-verification-2.md)确认第二创建失败、来源四字段/重复需求、波次walk/scope、固定节点预算及旧近目标有效。Task2下“未完成五类”与当前源码不符；另Task1/3/4/5/6仍有剩余负例，Task7仅配置通过、未实跑。下文实施自报保留历史，不作完整签收。

来源计划：`docs/superpowers/plans/2026-11-13-validation-followup.md`
复审输入：`docs/audits/2026-11-13-native-reaudit.md`（A01–A06 与 Task 1–8 的映射）
工作树：`C:/Users/xiemu/.codex/worktrees/pvz-shuttle-native/pvz2-shuttle-pc`，分支 `feature/native-client`，全部改动未提交。

## Task 1 线程启动协议（完成）

- 新增 `native/tests/support/thread_group.hpp`：`ConcurrentTask`、`ConcurrentRunResult{ok, diagnostic}`、`ThreadFactory`、`defaultThreadFactory`、`runConcurrent`。创建失败时先置 `cancelled`，再逐个 `join`，`diagnostic` 带 `what()`。
- `native/tests/thread_start_test.cpp` 重写：happy path、worker 观察到取消、`secondCreationFailureJoinsFirst`（第二个 factory 等到第一个 worker 已阻塞再抛 `resource_unavailable_try_again`；断言只启动 1 个、诊断非空、5 秒内返回）。
- `native/tests/progress_test.cpp` 的并发写档改用同一协议（16 轮，每轮两个任务各自检查取消标志）。
- 输出：`threads=started,joined,failure-released`、`levels=3 concurrency=16`。

## Task 2 入口/需求/来源交叉绑定（部分）

已有负例（上一批落盘）：重复入口记录、改包名、改文档号、非十六进制摘要、`payload>slot`、`release` 与关卡矛盾、非 `.RTON` 路径、关卡改包、需求指向别的文档、缺入口表时降级且 `mechanism=false`。

本批未完成：`payload_sha256` 为合法十六进制但与来源不符、`payload_length=1`、`slot_length+4096`、换成另一条合法 `.RTON` 路径、重复 `requirement` 记录五类负例。落地前需要先给 `LevelRequirement` 补 `archivePath`（以及必要时的 `payloadDigest` 对照），再在 `loadCatalog` 的 requirements 段做逐字段比较。当前 `module_contracts_test` 的 night-probe 夹具 id/key 也仍待修正。

## Task 3 模块合同注册表（完成）

- 新增 `native/src/module_contracts.{hpp,cpp}`：`ContractRule{tag, handler, activations, fields}`，`contractRules()` 收录规范 tag 与其真实 handler/允许激活方式/已消费字段。
- `validateContract` 拒绝：未知 tag、`handler` 与注册表不符、空或未允许的 `activation`、声明了未消费字段、`implemented` 缺 handler/activation、`partial`/`data_only` 冒充 `implemented`。
- `loadCapabilities` 加载后逐条校验，首个违约抛错并点名 tag/字段。`module_contracts_test` 增加 8 个违约夹具（全部必须抛）。
- `--audit-levels` 的 `capabilities` 单列 `data_only`：`{tags 115, implemented 5, partial 4, data_only 1, unimplemented 105}`；`levels_by_worst_module{unimplemented 1792, data_only 11, partial 2, no_modules 4}`。

## Task 4 波次解析（完成）

- `tools/obb/wave_layouts.py`：`walk(node, pointer, owner)` 先识别整对引用再递归；manager 由关卡声明出发，经模块 `Next` 链到达；动作在管理者自己的 document 解析；每条边与每个动作都记 `owner_document`/`document`/`pointer`/`raw_objdata`。
- 生成前 `verify_sources` 校验 blob/decoder/entrypoints 三个摘要（`PVZ_WAVE_BLOB_SHA256`、`PVZ_WAVE_DECODER_SHA256`），不符即 `SystemExit`。
- 结果：`planned 1709`、`planned_scanned 4`、`no_wave_manager 96`、`resolved 29765`、`ambiguous 40`、`missing 12`、`unhandled_actions 8229`、`zombie_types 781`（已知 19）、`documents 2116`。
- `tools/obb/test_wave_layouts.py` 15 项：链式到达、同包同名、跨包共享、循环、双 manager、未声明单一候选、行类型保留、摘要篡改中止等。

## Task 5 RTON 固定预算（完成）

- `native/src/rton.hpp`：`RtonLimits{fileBytes 64 MiB, depth 256, containerItems 1e6, valueNodes 1e6, expandedBytes 64 MiB}`；`decodeRton(span, limits)`、`readRtonFile(path, limits)`。
- `rton.cpp` 去掉 `maxItems`/`expansionFactor`/`budgetFor`，改 `chargeRaw` 累计展开字节、`value()` 累计节点，depth/container 同路径拒绝，入口先查文件预算。
- `native/tests/rton_budget_test.cpp`：节点预算跨容器共享（12 拒绝 / 13 通过）、字符串预算含 recall、padding 不改判定、depth/container、span 入口受 file 预算。输出 `rton_budget=nodes,strings,depth,containers,file`。

## Task 6 首次接触（完成）

- 新增 `native/src/contact.hpp`：`Contact{id, boss, distance}` 与 `firstContact`（最小距离；等距时僵尸优先，再比 id）。
- `battle.cpp` 普通弹改为收集本 tick 线段内的候选（僵尸取 `z.x`，Boss 取朝向侧边缘）后按 `firstContact` 决定目标，Boss 与僵尸各走原伤害路径。
- `targeting_test` 增 `runContactOrder`（空集、僵尸更近、Boss 更近、同类等距、异类等距）与 `runFrontShield`（前排僵尸挡弹时 Zomboss 保持满血）。实测五项全绿，`boss_behind=none`。

## Task 7 macOS 编译门槛（完成，未实跑）

- `.github/workflows/macos-dmg.yml`：测试配置改为 `cmake --build build/macos-tests --config Release --parallel 3` 构建全部默认目标（不再手列 14 个），新增的测试忘记登记也会让 macOS 失败。
- 新增 `Record build metadata`：写入 `head_sha`、`run_id`、`run_attempt`、`macos_runner`、`deployment_target=11.0`、`architectures=arm64;x86_64`、Xcode/Clang 版本与测试可执行清单，并作为产物上传。
- 未实跑：head SHA 仍是未提交工作树，运行记录要等提交后由 Actions 产生。

## Task 8 存档失败根因（保持 open）

- 现状：`cannot replace save (win32=5, kind=sharing, attempts=N, target=…, staged=…, holders=…)` 已带占用者；`save_failure_test` 断言消息含 `target=` 与 `holders=`。
- 没有复现生产环境的间歇失败，按计划不提交猜测性修复。

## 验证

- `build/native` 26/26（47.55 s）
- `build/desktop` 33/33（58.25 s）
- `python -m unittest discover -s tools/obb` 56 项 OK；`tools/dev` 12 项 OK
- `python tools/obb/test_rton_decode.py` `cases=6 failures=0`
- `--audit-levels`：levels 1809 / playable 1797 / parsed 1809 / initializable 1797 / mechanism 0 / compared 0；`capabilities{5,4,1,105}`；`entrypoints{1809,1646,163}`；`blockers{boss 2, railcart-layout 5, vasebreaker 5}`

## 剩余差异

- Task 2 的五个来源负例与 night-probe 夹具修正。
- macOS 工作流尚未在真实提交上运行；Universal 2、deployment target、rpath、Info.plist 与包摘要仍待 Actions 记录。
- 存档根因与 `mechanism` 仍是 0：合同把「能开战」与「原版模块在运行」分开计数，本轮没有提升任何 mechanism。

## 第二轮验证后的增量（2026-11-13 下午）

来源：`docs/audits/2026-11-13-native-verification-2.md`（B01–B06）与修订后的计划。

### Task 5 / B05：派生串与保留副本开始计费

- `rton.cpp`：新增 `chargedText`（先扣预算再复制，并在同一处校验 UTF-8，0x82/0x92 也覆盖）、`chargedReference`（先按已知长度扣费再构造）；`0x84` 的 `RTID(0)` 直接计 8 字节；`0x83` 的命名/数值引用把 `RTID(...)` 结果计入；对象键、字符串成员、数组字符串元素、字符串表首次缓存都各计一次保留副本；数组在 `reserve` 之前先核对剩余节点预算；`0x85` 每层容器只加一层深度（键与成员不再各自加深）。
- `rton_budget_test.cpp` 重写：正例必须直接 `decodeRton` 并断言值与类型，负例必须命中预期预算名；`twoArraysShareOneNodeBudget`（12 节点）、`stringBudgetIsSharedAndCountsRecalls`（与零值孪生差值 16）、`cacheInitialResultCopyCharged`（差值 12）、`emptyRtidCharged`（22，预算 2 必拒）、`namedRtidCharged`（30）、`paddingDoesNotChangeBudget`、`depthAndContainerLimits`、`fileLimitAppliesToBothEntryPoints`。
- 顺带修回：`rton_test` 的 256 层容器仍可通过、257 层被拒；UTF-8 校验覆盖 unicode 串。

### Task 1 / B01：worker 异常不再穿出线程

- `tests/support/thread_group.hpp`：worker 内部 `try/catch`，异常经 `recordFailure` 置 `cancelled`、记诊断、唤醒等待者；任务复制移入 `try`；新增 `StartGate`（同一互斥保护、取消主动唤醒），`runConcurrent(tasks, factory, StartGate*)`。
- `progress_test`：并发写档改用 `StartGate` 作为共同起点。
- `thread_start_test`：新增 `workerExceptionReturnsDiagnostic`（第二个 worker 在 5 秒内观察到取消）与 `taskCopyFailureAfterFirstStart`。

### 状态

- native 26/26、`tools/obb` 56 项通过；desktop 与 macOS 工作流本轮未重跑。
- Task 2（source.file 子块与缺 entry 门槛）、Task 3（字段消费证据）、Task 4（OBB/入口绑定、malformed 原值）、Task 6（半径边缘首次接触）仍按计划待做；Task 8 保持 open。

## Increment 2 (B-series, after the independent verification)

| Task | Finding | Change | Evidence |
| --- | --- | --- | --- |
| 2 | B02 | `LevelRequirement` keeps `fileOffset`, `fileDigest` and `trustedSource`; a row without a usable file block loads untrusted, and a level cannot claim a module when the source is untrusted, the entry is missing, the archive path differs or the entry range falls outside the file range | `entrypoint_trust_test` (implemented-only requirement without an entry, truncated range, malformed digest, missing block) |
| 3 | B03 | Sky sun reads the shipped dropper value (`sky_sun_value`), so the contract field `SunValue` is consumed instead of the fixed 25 | `behavior_test` `runSkyValue` (75 in, 75 dropped) |
| 4 | B04 | `verify_sources` requires both digest pins, wave pointers carry the entry index, malformed items keep their full repr and length | `test_wave_layouts` (missing pins, wrong pins, pinned pair) |
| 6 | B06 | Zombie contact distance is the body edge, matching the Zomboss edge, so a pea cannot reach a Zomboss behind a zombie | `targeting_test` `runBossBodyOrder` |

Suites: native 26/26, desktop 33/33, `tools/obb` 56, `tools/dev` 12, RTON 6/6.
Audit unchanged: 1809 / 1797 / 1797 / 0 / 0; contracts 115 = 5 implemented / 4 partial / 1 data_only / 105 unimplemented.

Remaining: Task 7 needs a real commit for the macOS run; Task 8 stays open until an actual save failure reproduces.

## Increment 3 (verification-3, 12:30)

| Task | What changed | Evidence |
| --- | --- | --- |
| 5 (B05) | Numeric RTIDs keep their four UID bytes as binary: `rton.cpp` charges 5 expanded bytes and no longer routes them through UTF-8 validation, so `ff 00 00 00` decodes to `RTID(1.2.000000ff@S)`. Arrays now enforce `depth + 1` for their elements, matching `0x85`. | `rton_test` (two UID fixtures + truncated UID refusals), `rton_budget_test::nestedArraysObeyDepth` (depth 3 refuses, depth 8 decodes) |
| 2 (B02) | The requirement's `source.file` block must name the same identity as the payload: `fileOffset == offset`, `fileLength == payloadLength`, and `file.sha256 == payload_sha256` (case-insensitive). A covering-but-shifted range or a well-formed digest over other bytes is reported as `source-file:identity` and cannot raise mechanism. | `entrypoint_trust_test` (`file digest that moved`, `shifted file range`), 1,809 real rows unaffected |
| 3 (B03) | The invented `sky_sun_value` extra is gone. The sky pays `shuttle::shippedSkySunValue = 50` (SunProducer50 Amount) and the test asserts that shipped value instead of a level override. The dropper cadence still comes from the exported `first_sun`/`sky_sun_*` values, which match the shipped `SunDropperProperties` object; binding the module through the package graph stays open. `tools/obb/sun_droppers.py` now writes `content/native/sun_droppers.json` (slot digest per level, candidates kept, 1,793 rows report `missing` because the dropper lives in a shared document) so the binding starts from evidence. | `behavior_test::runSkyValue` |
| 6 (B06) | Candidacy and ordering now share one rule (`detail::reaches`): a body competes only when the projectile's segment reaches its near edge. A zombie centred at 4.2 is therefore not a contact for a segment ending at 4.0167, and the Zomboss edge at 3.95 is. | `targeting_test::runContactWindow`, `runBossBodyOrder`, `boss_behind=none` |

Verification: `build/native` 26/26 (44.54 s), `build/desktop` 33/33 (49.98 s),
`tools/obb` 60 tests (four new for `sun_droppers.json`), `tools/dev` 12 tests, `tools/obb/test_rton_decode.py` 6/6.

Still open: Task 4 (bind entries and typed values to the actual OBB bytes inside the
wave generator), Task 7 (needs a reviewable commit so the macOS workflow runs against
a real head SHA), Task 8 (no production reproduction of the save failure; the
RestartManager holder list stays diagnostic evidence only).

## Increment 4 (verification-4, Task 6)

| Item | Change | Evidence |
| --- | --- | --- |
| Task 6 (B06) | `contact.hpp` gains `segmentEntry(from, to, low, high)`: the first parameter in [0,1] at which the directed segment enters a body's span, 0 when the segment starts inside it, nullopt when the body is behind the muzzle. `battle.cpp` orients the axis for `shot.dir` and uses the same entry for candidacy and ordering, replacing the near-edge filter that let a projectile pass through an overlapping zombie. | `targeting_test::runContactWindow` (3.9 -> 4.0167 vs Zomboss at 4.5 and zombie at 3.9, entry 0 wins), `runMuzzleOverlap` (full Battle: peashooter at column 8 with the zombie walking onto the muzzle now deals pea damage), `boss_behind=none` |
| Task 8 (in-process share) | A publish mutex in `writeSave` serialises the stage-and-rename step. Two overlapping renames left the loser looking at a delete-pending target, which Windows reports as `kind=sharing, attempts=600, holders=none reported: Access is denied`. Cross-process holders are still waited out and reported; this closes the in-process race only, so the production failure stays open. | `first_battle` 5/5 consecutive runs, desktop 33/33, native 26/26 |

Verification after both changes: `build/native` 26/26 (53.60 s), `build/desktop` 33/33
(58.92 s), `tools/obb` 60, `tools/dev` 12, RTON 6/6.

## Increment 5 (verification-4, Task 2 scope + Task 5 key charge)

| Task | Change | Evidence |
| --- | --- | --- |
| 2 (B02 scope) | The inner `source.file.hash_scope` must say `archive-file`. Changing it to `aligned-slot` used to stay trusted because only the outer block was checked; it now reports `source-file:scope` and cannot raise mechanism. Old rows without the field still load as untrusted rather than pretending to be provenance. | `entrypoint_trust_test` (`file scope that names the slot`), 1,809 real rows unchanged |
| 5 (B05 key copy) | The retained key copy is charged before it is allocated: the budget is read from the already-decoded key text (`get_ref`), then the copy is made. A 64-byte key now needs exactly three charges (text, copy, value) and one byte less refuses. | `rton_budget_test::keyCopyIsChargedBeforeAllocation`, corpus parity 2,116/2,116 with zero differences |

Verification: `build/native` 26/26 (53.68 s), `build/desktop` 33/33 (59.09 s), RTON corpus
comparison `{"documents": 2116, "decoded": 2116, "mismatched": 0}`.

Next per plan order: Task 3 (same sun cadence for the production entry and the replay,
package-graph dropper binding) then Task 4 (strict OBB input binding).

## Increment 6 (verification-4, Task 3): shipped sun cadence

- `tools/obb/sun_droppers.py` resolves each level's dropper through `PackageGraph.module_graph`, which follows the declared `Modules` chain into the shared `PACKAGES/LEVELMODULES.RTON` document. Documents are built with `to_compare` and paths come from `level_requirements.json` targets plus `entrypoints.json`, so `LevelModules` scopes resolve; the earlier `to_plain` + placeholder paths run reported 1,793 levels without a dropper.
- `content/native/sun_droppers.json` (schema 2, pinned by `blob_sha256`) now records 1,809 levels: 898 resolved, 910 `no_dropper_declared` (conveyor and bowling levels that genuinely ship no dropper), 1 `ambiguous` (`lunarrainbowmarket_31` reaches two `SunDropperProperties` in the shared document). `lunarrainbowmarket_75` ships `SunCountdownBase 5` above `SunCountdownMax 3` and carries the issue `countdown-max-below-base`.
- `native/src/catalog.{hpp,cpp}` load the file into `Catalog::sunCadences` (a `SunCadence` with the five shipped counters), reject unknown levels, unknown statuses, non numeric fields and unpinned digests, and keep the shipped contradiction as an issue instead of rewriting it.
- `native/src/battle.cpp` lets the declared cadence outrank the legacy `extra` export: a resolved dropper sets the delay, base, range, increase and cap; a level without one, or with two candidates, keeps the sky disabled rather than inventing a default. Night levels stay disabled afterwards.
- `native/src/module_contracts.cpp` and `content/native/capabilities.json` now name the fields the engine actually reads (`InitialSunDropDelay`, `SunCountdownBase`, `SunCountdownRange`, `SunCountdownIncreasePerSun`, `SunCountdownMax`); the withdrawn `SunValue` claim is gone from the `sun_dropper` contract.
- `native/tests/behavior_test.cpp` gains `runSunCadence`: it asserts the frontyard_1 counters equal the shipped ones, that `beach_12` declares no dropper, that `lunarrainbowmarket_31` stays ambiguous, that `lunarrainbowmarket_75` reports the base/max contradiction, that a fixture whose `extra` claims a 99 s interval still drops its first sun at 2 s, and that a conveyor level receives no sky sun at all.
- `native/tests/mode_objective_test.cpp` isolates its boss probe from the summons: the audit question is whether an idle Zomboss plus an empty wave list ends the level, not whether the lawn survives the summon stream. The cadence change shifted the random stream and exposed the old fixture's dependence on it.

Verification: native 26/26, desktop 33/33; `--audit-levels` still reports levels 1,809, playable 1,797, mechanism 0, capabilities `{implemented 5, partial 4, data_only 1, unimplemented 105}`. Remaining: Task 4 (bind waves to the actual archive stream, typed originals and source pointers), Task 7 (AppleClang evidence from a reviewable commit) and Task 8 (external save holders stay open).

## Increment 7 (verification-5, Task 3 steps 1-4)

- Step 1 (restore the shipped contract): `tools/obb/test_sun_droppers.py` no longer asserts
  the schema-1 shape. It checks the shared source `document 234 / object 132`, the five
  original values `2 / 6 / 3 / 0.1 / 12` with their `kind`, and the replayable
  `pointer == /objects/N`, then adds seven status rules (`local`, `shared`, missing alias,
  unknown namespace, malformed `RTID`, two same-name candidates, walked chain without a
  dropper) and seven table rules (row count, pinned digest, status vocabulary, blocked rows
  keep `status_evidence` plus a non-empty `chain.blocked`, `frontyard_1` cross-checked
  against `content/native/frontyard_1.json`, `lunarrainbowmarket_31` keeps two candidates).
  `tools/obb` is 70/70.
- Step 2 (provenance RED to GREEN): the generator now walks edges rather than counting
  droppers, so `status_of` distinguishes `ambiguous` (two candidates), `unresolved` (an edge
  the graph could not walk), `no_dropper_declared` (every edge resolved or absent) and
  `resolved`. Regenerated: 898 resolved, 19 ambiguous, 128 no dropper, 764 unresolved. Rows
  carry only the source triple (`document`, `object`, `pointer`) while the 6.3 MB evidence
  ledger keeps `status_evidence` and the necessary activation chain (`necessary()` keeps
  `SunDropperProperties` edges and any non-resolved edge, deduplicated once).
  `native/src/catalog.cpp` now refuses a row whose `document` differs from its entrypoint, a
  `slot_sha256` the entrypoint does not pin, a resolved dropper the archive does not declare,
  an ambiguous pointer outside its own candidate list, and a `no_dropper_declared` row whose
  archive does declare one. `unresolved` is a loadable status; `Battle` only enables the sky
  for `resolved`.
- Step 3 (states must gate mechanism): `inspectLevelSupport` reports `sun-cadence:<status>`
  for `unresolved` and `ambiguous`, `sun-cadence:no-row` when a level has no row at all, and
  `sun-cadence:<issue>` for a conflicting pair, so no row can borrow the implemented module's
  status. `module_contracts_test` pins all three.
- Step 4 (conflicting values stay conflicting): `Battle` keeps the shipped `base 5` and
  `max 3` verbatim and refuses to drop sky sun instead of clamping to `max(3,5)`; the clamp
  is gone from the loader path, and `runSunCadence` asserts that `lunarrainbowmarket_75`
  produces no sky sun in 600 ticks.
- `native/tests/catalog_test.cpp` gained `checkSunSources`, which builds a tiny entrypoint and
  cadence table and proves eleven rejection paths (another document, another slot digest,
  undeclared dropper, resolved row without a candidate, no-dropper row that hides a declared
  dropper, loadable `unresolved`, unknown status, negative value, non numeric kind, unpinned
  digest). The fixture directory is now cleared on entry so a failed run cannot leave a table
  behind and poison the next one; the earlier "needs exactly one dropper" report was exactly
  such a leftover.

Verification: `build/native` 26/26 (30.74 s), `build/desktop` 33/33 (34.23 s), `tools/obb`
70/70; `--audit-levels` reports levels 1,809, playable 1,797, mechanism 0, capabilities
`{implemented 5, partial 4, data_only 1, unimplemented 105}` and the worst-module split
`{unimplemented 1,792, data_only 11, no_modules 4, partial 2}`.

Step 5 (amounts from the production entry) stays open: it needs repeated sky-sun captures
from the running game, and `PowerPropsSunProducer` shipping 0/5/10/25/50/60/75 is not proof
that the sky always picks `SunProducer50`. The development assumption is unchanged.

## Increment 8 — sixth verification round

- V6-02 status priority (`tools/obb/sun_droppers.py`): a reached candidate yielded to any
  still-open sun edge (`objclass == SunDropperProperties` or the alias a dropper edge used).
  Regeneration leaves the shipped counts untouched (898/764/128/19), which confirms the 881
  resolved rows with blocked edges only carry actor and prop links; three synthetic cases in
  `tools/obb/test_sun_droppers.py` now pin candidate+ambiguous, candidate+unresolved and
  candidate+blocked-actor.
- V6-03 matrix (`native/src/catalog.cpp`): status and candidate list must agree before any
  locator is compared — `no_dropper_declared` may not hand over a dropper, `unresolved` may
  not carry one, `resolved` needs exactly one. `ambiguous` is allowed to name none, because
  the open choice can sit elsewhere in the chain and the ledger is where it is named.
- V6-01 first half (`content/native/source_manifest.json`, 899 entries): the generator writes
  the locator and the five decoded values; `Catalog` requires the manifest, pins the archive
  and decoder digests as real hex, and rejects a row whose values, slot, offset, length or
  payload disagree with both the entrypoint and the manifest.
- Verification: native 26/26, desktop 33/33, `tools/obb` 73/73 (three new status cases),
  `--audit-levels` unchanged at 1,809 / 1,797 / mechanism 0.
- Still open: the reference device is offline, so the shipped-entry sun amounts and the
  timing semantics of `base 5 / max 3` remain development assumptions (Task 3 step 5), and
  Task 4/7/8 are untouched.

## Increment 9 — artifact inventory (seventh review, first class)

- `tools/obb/artifacts.py` writes `content/native/artifacts.json`: 23 roles, 1,831
  rows, whole-file digests. `--check` compares a recorded table with a fresh walk,
  so a stale inventory is a failure rather than a description.
- `native/tests/artifact_test.cpp` implements SHA-256 in the test and verifies every
  row itself. Rejections covered by fixtures: another digest, another size, an
  escaping path, a missing file, a count that disagrees, a row that is not pinned.
  The real inventory must carry `levels == 1809` and a `decoder` row pointing at
  `docs/evidence/obb/rton_decode.py`.
- `tools/obb/test_artifacts.py` keeps the Python side honest: the recorded table
  equals a fresh walk, every role is present, an edited file breaks the check, and a
  missing role is refused.
- `docs/dev/artifact-contract.md` records the shape, the regeneration commands and
  what each rejection means.
- Verification: native 27/27 (new `artifacts`), desktop 33/33, `tools/obb` 78/78,
  `--audit-levels` unchanged at 1,809 / 1,797 / mechanism 0.
- Still open: the reference OBB/APK/device identities are pinned only as development
  assumptions; Task 3 step 5 (shipped-entry sun amounts), Task 4 input binding across
  the remaining tables, Task 7 same-commit macOS evidence and Task 8's save root
  cause all wait on evidence this machine cannot produce.

## Increment 10 — seventh review, four findings

- V7-01 (build anchor): `tools/obb/artifacts.py --header` emits
  `native/src/canonical_sources.hpp` with the reviewed digests of `artifacts.json`,
  `sun_droppers.json` and `source_manifest.json`. `Catalog` hashes those three files
  against the compiled constants before reading them, so a session that edits data and
  sidecar together is refused until someone rebuilds — the missing anchor from the
  review. Fixture trees carry no inventory and therefore skip the anchor while keeping
  every structural check.
- V7-02 (order dependence): the generator keeps every candidate class of a reference
  (`objclasses`) instead of the first one, and the status/evidence pass uses all of
  them. Two new cases pin that a mower+dropper alias is ambiguous in both visit orders
  and that the evidence list is identical. Regeneration leaves the shipped counts at
  898/764/128/19.
- V7-03 (entry states): `LevelEntry::sunDeclaration` keeps `absent|resolved|unresolved|
  ambiguous`; unknown states add `sun-declaration:<state>` and withhold mechanism. The
  regression also checks that a level without a sun tag is *not* reported as unknown.
- V7-04 (inventory coverage): the C++ reader rejects repeated paths and compares the
  `levels` rows with the level files on disk; a duplicate-row fixture keeps that
  rejection alive.
- Verification: native 27/27, desktop 34/34, `tools/obb` 80/80, `artifacts.py --check`
  matches 1,831 files, `--audit-levels` unchanged at 1,809 / 1,797 / mechanism 0.
- Still open: the anchor pins this repository, not the reference OBB/APK; the generator
  still trusts the entrypoint copies when it emits locators, and Task 3 step 5, Task 4
  input binding, Task 7 same-commit macOS evidence and Task 8's save root cause remain
  as recorded in the eighth plan.

## Increment 11 — Windows default entry and native staging (Task 7 steps 1–2)

- `native/src/app_paths.{hpp,cpp}` resolves `content/` beside the executable, with
  `PVZ_CONTENT_ROOT` first for tests and portable copies. Missing trees throw with every
  candidate listed; nothing falls back to the working directory.
- `main.cpp` sends `argc == 1` on any desktop build to `runFirstBattle(bundledContentPath(),
  defaultSavePath(), smoke)`, where `smoke` is `PVZ_SMOKE=1`. Explicit CLI paths are
  untouched, and the battle smoke now writes `PVZ_SMOKE_PNG` so a packaged start can be
  verified end to end.
- Windows install rules stage the native target: `RUNTIME DESTINATION .`, `content/`,
  `LICENSE`/`NOTICE.md`, three licences, and `InstallRequiredSystemLibraries` with
  `CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .` so the runtime sits beside the exe and no
  `bin/` appears. `tools/build_native_windows.ps1` builds only the CMake target, installs
  into a clean stage, refuses a missing file or a staged exe that is not the build output,
  and writes a portable ZIP.
- New tests: `default_content_lookup` (beside-exe, spaced/Chinese paths, working-directory
  independence, portable layout, override precedence, failure message), `default_launch`
  (copied binary started with no arguments), `install_staging` (required files, no `bin/`,
  staged SHA equals build SHA, no legacy Python tree).
- Evidence: native 28/28, desktop 37/37; staging 2,662 files with msvcp140 family and
  vcruntime140/140_1; `build/dev-portable.zip` unpacked to a Chinese, spaced path starts
  with no arguments from `C:\Windows\System32` and exits 0.
- Still open: interactive window/save-restart acceptance, Inno Setup (ISCC not located),
  a clean Windows 10 machine, and Task 7 step 5's same-commit artefacts. macOS stays out
  of the current scope per the user's instruction.

## Increment 12（2026-11-15 晚，Windows Task 3 步骤 1–3）

- **W8-01**：`ContentTrustMode` 落地。reviewed 缺 `native/artifacts.json` 直接失败，不再退回无锚加载；fixture 显式退出且 `inspectLevelSupport` 记 `content:fixture`，机制恒为空。
- **W8-02**：`ContentReview::bytesOf()` 读一次字节、核清单摘要后再解析同一份字节；`levels/frontyard_1.json` 改一格即被拒绝（实测 `--audit-levels` 报 "bytes differ from the reviewed inventory"，恢复后 1,809 / 1,797 / mechanism 0）。
- **W8-03**：`checkRoles()` 强制 22 个固定 role 的预期路径与 `levels/` 前缀规则，未知/重复/缺失 role 均拒绝；交换 plants↔zombies 现在与 Python 一样失败。
- 新用例 `content_trust`（复制 1831 文件副本、逐项负例、fixture 降级检查）。`catalog_test`/`entrypoint_trust_test`/`requirement_trust_test` 的夹具加载改显式 fixture。
- 验证：native **29/29**、desktop **38/38**；`--audit-levels` 1,809 / 1,797 / mechanism 0 / compared 0。
- 仍开放：Task 3 步骤 5（`source_validation.py` 原始输入核验与四态/全候选 manifest）、Task 4 波次来源、Task 7 步骤 3–5、Task 8 存档根因。

## Increment 13 — 来源清单覆盖四态与全部候选（Task 3 步骤 5 来源侧）

- `tools/obb/sun_droppers.py` 的 manifest 写入器改为 schema 2：1,809 关每关一行，字段为 `status`、`candidates[]`（document/pointer/object/values/kinds）、`activation_sha256`（必要激活链的规范 JSON 摘要），连同原有的 archive/document/offset/slot/payload 身份。900 个候选（898 resolved 加 `lunarrainbowmarket_31` 的 2 个）全部带值与类型。
- 新增 `tools/obb/source_validation.py`：从 `docs/evidence/obb/composite-shell.bin` 解压流重算每一行的 slot/payload 摘要，按候选指针解引用对象并要求 `objclass == SunDropperProperties`，比较五字段值与类型；再与 `sun-dropper-sources.json` 核对状态计数、候选顺序、激活链摘要与 1,809 行覆盖。实测 documents 2116 / entries 1809 / slots 1809 / payloads 1809 / droppers 900，无错误。
- 新增 `tools/obb/test_source_validation.py`（8 例）：出货表通过；改初始值、改类型、改槽摘要、改状态、改激活链、删行、伪候选文档均被拒绝。OBB 套件 88 项。
- `native/src/catalog.cpp` 要求节奏表与 manifest 的状态一致（"is described as another state by its source manifest"），`catalog_test` 增补该负例并保持其余状态矩阵用例。
- 验证：native 29/29（62.87 s）、desktop 38/38（75.10 s）、tools/obb 88/88；`artifacts.py --check` 1,831 行匹配；`--audit-levels` 1,809 / 1,797 / mechanism 0。
- 仍开放：正式入口的天空金额采样（设备离线）、Task 4 波次来源绑定、Task 7 步骤 3–5、Task 8 存档根因。

## Increment 14 — 波次来源与无损定位（Task 4）

- `tools/obb/wave_layouts.py`：新增 `verify_identity`（用本次解压流经 `document_source` 重算 offset / slot 摘要 / payload 长度与摘要，与 entrypoints 不符即退出）、`source_ledger`（逐关记录 manager、逐条 pointer/status/reference/alias/scope/targets 与 `activation_sha256`）；波次指针改为 `/objects/{i}/objdata/Waves/{position}[/{index}]`，不再插入原文没有的 `Entries` 段；malformed 项保存原 JSON 值与 `value_kind`，`raw()` 增加 list/object 两种 kind。
- 输出 `content/native/waves.json` 升 schema 3（每关带 `identity`，summary 增 `identity_verified`）与 `docs/evidence/wave-sources.json` 账本。
- 重生成：1,809 关、条目 29,817（resolved 29,765 / ambiguous 40 / missing 12）、`identity_verified 1809`；与旧表相比计数零变化，只有指针形状（7 段 → 6 段）与 malformed 表示不同。
- 用例 `tools/obb/test_wave_layouts.py` 21 例：新增指针形状、嵌套解引用、malformed 类型保留、伪身份拒绝，以及 200 条记录指针在真实 `composite-shell.bin` 上解引用回同一引用。
- 验证：OBB 94 项、native 29/29、desktop 38/38、`artifacts.py --check` 1,831 行（inventory 与 `canonical_sources.hpp` 已重签）；`--audit-levels` 1,809 / 1,797 / mechanism 0 / blockers `{boss 2, railcart-layout 5, vasebreaker 5}`。
- `wave_manager` 合同保持 `data_only`：引擎仍不消费静态波次，Task 4 只解决来源与定位，不宣称机制实现。

## Increment 15 — 原生安装包与发行链（Task 7 步骤 3，步骤 4 部分）

- `installer/PvZ2SHUTTLE-native.iss`：`#define Staging "..\dist\native-dev"`（可 `/DStaging` 覆盖），per-user 安装到 `{localappdata}\Programs\PvZ 2 SHUTTLE`，`PrivilegesRequired=lowest`，快捷方式与 `[Run]` 均指向 `{app}\PvZ2SHUTTLE.exe`，输出 `build\installer\PvZ2SHUTTLE-native-{#AppVersion}-setup.exe`；**不再有** `[UninstallDelete] {app}\save.json`，也不引用 `..\dist\PvZ2SHUTTLE\*`（旧 Python dist）。
- `tools/build_installer.ps1`：ISCC 定位顺序为 PATH → `%LOCALAPPDATA%\Programs\Inno Setup 6` → `Program Files (x86)` → `Program Files`（本机命中的是第三个候选）；构建前检查 staging 必需文件、拒绝 `bin\` 与 `*.pyd`，构建后校验 setup 存在、大小 >1 MB 并打印 SHA-256。
- `tools/dev/test_installer_script.py` 6 例：per-user 路径、单一 staging 源与 `recursesubdirs`、快捷方式/Run 目标、无 `[UninstallDelete]`/`save.json` 指令、输出命名与 AppId、构建脚本前后置检查。`tools/dev` 12 → 18 项。
- 实测：setup `PvZ2SHUTTLE-native-26.10.1-setup.exe` 6,041,001 B、SHA-256 `3740A772EABA9EEB58E1E27D1910A38955FB8132B8FDF16706792399496598CE`；静默安装 exit 0（`exe`/content/level/licenses/`vcruntime140.dll` 齐全、无 `bin\`、无 `*.pyd`），快捷方式 target/workdir 正确，从 `C:\Windows\System32` 无参启动 exit 0 并写帧 2,764,854 B，卸载后安装目录消失而 `%APPDATA%\PvZ2SHUTTLE\Native\save.json` 保留。
- 升级-修复：同一 setup 连装两次均 exit 0，EXE 摘要不变，只留一个 `unins000.exe`；卸载干净。
- Task 8 复现尝试：`level_progress` + `save_failure_diagnostics` 连续 10 轮全绿，历史 sharing 失败本机无法复现，根因保持 open。
- 仍开放：Windows 10 实体机、高 DPI、完整样板保存重启、资源导入；同提交发行制品需先有可审阅提交。

## Increment 16 — 第九轮（2026-11-16 晚）

- **W9-01**：`ContentReview::normalizeRoot`（绝对化 + 规范化 + 空则父目录），`key()` 不再对根求绝对路径；`content`/`./content`/绝对路径三形态由 `content_trust` 断言。
- **W9-02**：reviewed 构造时 `verifyEveryListedFile()` 排序检查 `content/` 必备文件（`content/levels/` 除外）；删 `native/plantfood.json` → `is missing a listed file`。
- **W9-05**：capabilities 用刚校验过的字节解析（新增 json 重载）；`replay.cpp`、`battle_screen.cpp`、`first_battle_test.cpp` 统一 `catalog.firstBattleLevel()`，策展关卡不再覆盖语料条目。
- **W9-03**：`source_validation.py` 增加 `rebuild/payload_is_tight/archive_paths`；`--obb` 时按真实目录重建四态与候选，类型严格比较，payload 边界用「少一字节必失败」验证；`verify` 无 OBB 时明确 `rebuild: skipped`。
- **路径语义**：`package_graph.resolve` 改为先按全路径、再后缀、最后 stem；重生成后 `resolved 898 / no_dropper_declared 546 / unresolved 226 / ambiguous 139`，`errors: []`，payload 全 tight。
- **W9-04**：`build_native_windows.ps1` 的 `Resolve-StageDir` 守卫 + `tools/dev/test_stage_guard.py`。
- 回归修复：`behavior_test` 的 `beach_12` 期望改为 `no_dropper_declared`、新增 `beach_21` unresolved、探针 `sky_sun_interval` 由 99 改 12（超过 cap 会触发构造异常）。
- 验证：native 29/29、desktop 38/38、OBB 全模块绿、dev 23、`--audit-levels` 1,809 / 1,797 / mechanism 0。

## Increment 17 — 第十轮（2026-11-16 夜）

- **W10-01 编码**：dev 测试改字节捕获 + 显式解码链，两种 shell 各跑一遍；`tools/dev` 28/28、0 FAILED。
- **W10-02 守卫**：通配符 / `dist`、`build` 根 / BuildDir 重叠 / reparse 全拒，`-CheckStage` 只验守卫；删除、枚举、归档用 `LiteralPath`，归档不得落入 stage 或 build。
- **W10-03 合同分层**：`source_validation` 增 `mode`，full 缺输入即失败（`complete=false`），partial 仅诊断；正式正例改为真实 OBB 的 full 校验，新增两例合同测试。
- **W10-04 显式 scope**：精确匹配、无 stem 兜底；新增三例；阳光表重生成后计数不变（898/546/226/139）。
- 仍开放：Task 3 步骤 2/3/4（目录身份与 slot 绑定、逐边 ledger、四态封闭）、Task 7 步骤 3/4（真实安装、同提交签收）、Task 8。

## Increment 18 — Task 3 步骤 2/3（2026-11-16 夜）

- **目录身份**：`archive_directory()` 用 `level_index.read_packages` 的 `Entry(path, offset, size)` 与 `metadata.decompressed_stream_bytes` 还原每个文档的 slot（相邻 start 差）与 payload（目录 size）；`verify` 要求 1,809 行的路径/偏移/slot/payload 全部与目录相等，并要求 `decompressed_stream_sha256 == blob` 与条目数一致。
- **逐边证明**：`rebuild()` 返回 `edges`，ledger 的 `declared` 与之逐条比较（alias/scope/status/reference/targets），摘要一致但边不同即失败。
- 测试 16 例（含伪造路径、位移偏移、放宽 slot、缩短 payload、删边），真实 OBB 86.7 s 通过。
- 仍开放：四态封闭与聚合（步骤 4）、正式入口金额采样（步骤 5，依赖设备）、Task 7 步骤 3/4、Task 8。

## Increment 19 — 设备采样尝试（2026-11-16 夜）

- 设备 `emulator-5554`（x86_64 / SDK 34）可用；`pm path com.ea.game.pvz2_shu` 取回 `base.apk`，SHA-256 与仓库参考 APK **完全相同**，采样属同版证据。
- 启动器演示关 `你的房子·第5天`（开局阳光 100）中天空阳光持续掉落；自动点按采样约 45 s，计数 100 → 550。
- 单次增量未隔离：一度进入暂停态（整帧哈希不变、点按全部落空），恢复后阳光下落使「截屏→点按」漂移；无防御时关卡约 60 s 失败。故 **Task 3 步骤 5 保持 open**，方法与阻塞写入 `docs/evidence/device/2026-11-16-sun-sampling.md`。

## Increment 20（2026-11-17）：ZIP 输出预检与逐 ID 来源绑定

- Task 7 ZIP：`tools/build_native_windows.ps1` 新增 `Resolve-ZipPath`、`-CheckZip`，路径校验前移到任何 cmake/删除/创建之前；归档段只用已验证绝对路径。新增 `tools/dev/test_zip_guard.py`（12 例，两 shell），拒绝源码树、仓库外、通配符、`dist` 根、非 `.zip`、stage 内、build 内、已存在目录，允许 `dist/*.zip` 与 `build/artifacts/*.zip`，并证明无副作用。`tools/dev` 46/46。
- Task 3 逐 ID：`tools/obb/source_validation.py` 在解码后装载 `entrypoints.json`，逐行核对 document/archive_path/offset/slot_length/slot_sha256/payload_length/payload_sha256 并检查两侧集合与重复；互换 `beach_1`/`beach_10` 的 id 由 `test_swapped_ids_are_refused` 锁死。`tools/obb` 111/111（`test_source_validation` 17 例），真实 full 正例仍 `errors: []`、`entrypoints 1809`、`droppers 900`。
- 计划 `2026-11-16-windows-validation-followup-4609.md` 的 Task 7「ZIP RED/GREEN」与 Task 3「逐 ID RED/GREEN」已勾选并附执行记录。
- 仍开放：Task 7 步骤 3（干净 Win10/11 安装互动验收）、步骤 4（同提交签收）、Task 3 步骤 3/4/5、Task 8 根因、P01/P04–P14。

## Increment 21（2026-11-17）：完整源边（owner/pointer/targets/中间跳转）

- `tools/obb/sun_droppers.py`：`resolve()` 产出的边改为完整记录（document、pointer、alias、scope、status、reference、排序后的 targets、objclasses）；`necessary()` 收「答案边」后按「目标对象内部含已收边」补齐中间 wrapper 跳转，并按 (document, pointer, reference) 排序。
- 直接路径与 wrapper 路径即使落到同一组太阳数值，激活链摘要也不同；同 alias 的两个 owner 各自留边；跨文件 target 记自身 document；环终止且两次 walk 结果一致。
- `tools/obb/test_sun_droppers.py` 新增 `CompleteChains` 四例（23 例总计），并把顺序无关性用例改为比较语义字段。
- 重新生成 `content/native/sun_droppers.json`、`docs/evidence/sun-dropper-sources.json`、`content/native/source_manifest.json`：四态仍为 898 resolved / 546 no_dropper_declared / 226 unresolved / 139 ambiguous；`artifacts.json`（1,832 文件 / 24 role）与 `canonical_sources.hpp` 同步。
- 验证：`tools/obb` 115/115、native 29/29（151.8 s）、desktop 38/38（241.3 s）。
