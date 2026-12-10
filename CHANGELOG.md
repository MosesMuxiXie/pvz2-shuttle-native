### 第十一轮（续）：完整源边与中间跳转

- 阳光链的每条边现在带 owner document、源指针、全部 targets 与状态；`necessary()` 会补上通往答案的中间 wrapper 跳转，直接引用与经包装引用因此得到不同的激活链摘要。
- `CompleteChains` 四例锁住 direct/wrapped 差异、同 alias 多 owner、跨文件 target 文档与环终止；`tools/obb` 115/115，native 29/29，desktop 38/38。
- 重新生成三份阳光产物后四态计数不变（898/546/226/139），`artifacts.json` 与编译期锚同步更新。

### 第十一轮：ZIP 输出预检与逐 ID 来源绑定

- 打包脚本新增纯函数 `Resolve-ZipPath`：归档目标必须在 `dist\`/`build\` 之下、不落在 stage 内或 `build\` 内、不与 stage 重叠、不含通配符、不是已存在目录、父路径无 reparse 点；校验在任何 cmake/删除/创建之前完成，新增 `-CheckZip` 只输出诊断。
- 归档段只使用已验证的绝对路径，父目录创建、删除与 `Compress-Archive` 全部走 `-LiteralPath`；`tools/dev/test_zip_guard.py` 以两个 shell 覆盖 12 个边界（含副作用哨兵），`tools/dev` 46/46。
- `source_validation` 逐 ID 绑定入口表：manifest 每一行都必须与 `entrypoints.json` 的 `document`/`archive_path`/`offset`/`slot`/`payload` 及两份摘要一致，并检查两侧集合相等与重复；互换两个关卡的 ID 现在会被拒绝（`tools/obb` 111/111，`test_source_validation` 17 例）。

### 证据：正式入口阳光采样（设备侧，未闭环）

- 模拟器安装包 SHA-256 与仓库参考 APK 一致（同版采样前提成立）。
- 首次采样记录天空阳光持续出现与计数变化，但单次金额未隔离；方法与阻塞见 `docs/evidence/device/2026-11-16-sun-sampling.md`。

### 第十轮（续）：来源身份落到目录与逐边证明

- `source_validation` 新增 `archive_directory`：路径、偏移、slot 与 payload 全部取自归档目录本身（slot 由相邻 start 导出），不再从被检表格抄写。
- 每个关卡行必须与目录逐项一致（`archive_path`/`offset`/`slot_length`/`payload_length`），整表还必须与解压流摘要、流长度、目录条目数相符。
- ledger 的 `declared` 边表改为与本次 walk 逐条结构比对，激活链摘要不再是唯一凭据。

### 第十轮（Windows 守卫与来源合同）

- 打包脚本守卫扩为纯函数边界：拒绝通配符、`dist\`/`build\` 根、BuildDir 双向重叠与 reparse 路径，删除与归档全用 `LiteralPath`，新增 `-CheckStage` 便于测试；`tools/dev/test_stage_guard.py` 按字节解码并同时覆盖 pwsh 与 Windows PowerShell（dev 28/28）。
- 来源核验分为 `full`/`partial`：full 必须带 OBB、entries、decoder 与 ledger，缺项即失败且 `complete=false`；partial 只做诊断并自我声明不完整。
- 显式路径 scope 只精确匹配：不存在不再回退同名 stem，`RTID(X@DOES/NOT/EXIST/KNOWN.RTON)` 判为 `unindexed_scope`。

﻿### 内容与来源的严格化（Windows 第九轮）

- 内容根先绝对化再规范化：`content`、`./content` 与绝对路径都能加载；完整必需文件集合在 reviewed 模式构造时校验，删掉一张表就失败。
- 阳光节奏来源清单升到 schema 2，新增 `tools/obb/source_validation.py`：从解压流重算 offset/槽摘要/payload，按指针解引用候选并做类型严格比较，按真实归档目录重建四态与候选（898 / 546 / 226 / 139，`errors: []`），并用「少一字节必须解码失败」验证 payload 边界。
- `package_graph.resolve` 改为路径优先的命名空间查找（含 `/` 的 scope 先按全路径命中），修正了「同 stem 文档被误判为歧义」的系统性偏差。
- 回放与正式入口共用 `catalog.firstBattleLevel()`：`frontyard_1` 的策展版本不再覆盖 1,809 关语料，但两条入口读到同一份受审关卡。
- 打包脚本新增 `Resolve-StageDir` 守卫：拒绝盘符根、仓库根、浅路径、仓库外路径与非 `dist\`/`build\` 目标，守卫先于删除与安装；`tools/dev/test_stage_guard.py` 5 例。
- 鍘熺敓瀹夎鍖咃細鏂板 `installer/PvZ2SHUTTLE-native.iss` 涓?`tools/build_installer.ps1`鈥斺€旇緭鍏ュ彧璁?CMake staging锛屾寜鐢ㄦ埛瀹夎鍒?`{localappdata}\Programs`锛屽揩鎹锋柟寮忎笌瀹夎鍚庤繍琛岄兘鎸囧悜娓告垙 EXE锛屽苟鍒犻櫎鏃у畨瑁呭櫒鍗歌浇鏃跺垹闄?`save.json` 鐨勮涓猴紱瀹炴祴 6,041,001 B 鐨?setup 闈欓粯瀹夎/鏃犲弬鍚姩/鍗歌浇鍏ㄩ€氳繃锛岀敤鎴峰瓨妗ｄ繚鐣欍€?

- 娉㈡璁″垝鏀圭敤鍘?`Waves` 宓屽鎸囬拡骞舵牳瀵瑰疄闄呰В鍘嬫祦锛歚content/native/waves.json` 鍗?schema 3锛岄€愬叧鍐欏叆 `identity`锛坥ffset/slot/payload 鎽樿锛夛紝29,817 鏉″紩鐢ㄧ殑 pointer 鍘绘帀铏氭瀯鐨?`Entries` 娈碉紱鏂板 `docs/evidence/wave-sources.json` 璐︽湰涓?6 渚嬬敤渚嬶紙鍚?200 鏉℃寚閽堝湪鐪熷疄娴佷笂瑙ｅ紩鐢級锛屼吉 entry 韬唤鍦ㄨ緭鍑哄墠琚嫆缁濄€?

- 闃冲厜鑺傚鐨勬潵婧愭竻鍗曞崌涓?schema 2 骞惰鐩栧叏閮ㄥ洓鎬侊細content/native/source_manifest.json 鐜颁负 1,809 鍏冲悇涓€琛岋紙鍚姸鎬併€佸叏閮ㄥ€欓€夈€乷bject銆佷簲瀛楁鍊间笌绫诲瀷銆佹縺娲婚摼鎽樿锛夛紝catalog.cpp 瑕佹眰鑺傚琛ㄤ笌娓呭崟鐨勭姸鎬併€佸€欓€夋暟銆佹Ы浣嶉€愰」涓€鑷达紱	ools/obb/source_validation.py 涓?8 渚嬬敤渚嬩粠瑙ｅ帇娴侀噸绠楄韩浠斤紝鏀瑰€?鏀圭被鍨?鏀圭姸鎬?鏀规憳瑕?鏀规縺娲婚摼閮戒細琚嫆缁濄€?

- 鍐呭鍙俊妯″紡锛歚loadCatalog` 鐜板湪鍖哄垎 reviewed 涓?fixture锛涙寮忓唴瀹瑰繀椤讳笌鍐呯疆娓呭崟閫愭枃浠跺尮閰嶅悗鎵嶈В鏋愶紝缂烘竻鍗曘€佹敼涓€鏍笺€佸鍒犳枃浠躲€佹敼娓呭崟鏈韩銆佷氦鎹?role 涓€寰嬫嫆缁濓紙`content:fixture` 浣垮す鍏锋案涓嶅０鏄庢満鍒讹級銆傛柊澧?`--audit-content-fixture` 璇婃柇鍛戒护涓?`content_trust` 鐢ㄤ緥銆?
- The packaged client now starts by double-clicking it: with no arguments the native
  build opens the battle screen using the data beside the executable and the normal
  user save directory, while every explicit CLI command keeps working. `PVZ_SMOKE=1`
  runs that same route headlessly for tests.
- Packaged data is located from the executable (`native/src/app_paths.{hpp,cpp}`) with
  an optional `PVZ_CONTENT_ROOT` override for portable copies, so a shortcut or a
  different working directory no longer changes what the client finds; a missing tree
  reports every directory it looked in.
- Windows install rules stage the native target with `content/`, licences and the MSVC
  runtime beside the executable, and `tools/build_native_windows.ps1` builds, installs,
  verifies the staged executable against the build output and can write a portable ZIP.
- Tests: `default_content_lookup` (path resolution, Chinese and spaced paths, working
  directory independence, override, missing-tree message), `default_launch` (packaged
  binary started with no arguments) and `install_staging` (staged tree complete, the
  executable is the build output, no legacy `bin/` or Python packaging).

- The reviewed digests now live in the build (`native/src/canonical_sources.hpp`, written
  by `tools/obb/artifacts.py --header`): editing the sun table and its source manifest
  together no longer loads, because `Catalog` hashes both against constants compiled in.
  Regenerating the header is the only way to change them. Fixture trees without an
  inventory keep the structural checks and skip the anchor.
- An entrypoint's sun declaration keeps four states. `unresolved` and `ambiguous` report
  `sun-declaration:*` and withhold mechanism instead of reading as "declares none".
- Ambiguity looks at every candidate class a reference resolved to, so swapping two
  objects of the same alias cannot turn `ambiguous` into `resolved`; the evidence list is
  sorted, which makes the verdict order-independent.
- The artifact inventory refuses duplicate rows and compares its level rows with the
  level files actually on disk, so keeping `count` and `roles` intact cannot hide an
  uncovered level.

- Every file the client loads is now listed with its real size and SHA-256 in
  `content/native/artifacts.json` (1,831 rows: 1,809 levels, the `content/native`
  contracts, and the RTON decoder). `native/tests/artifact_test.cpp` re-hashes each
  row in C++, refuses another digest, size, escaping path, missing file or a count
  that disagrees with the rows, and six negative fixtures keep that refusal alive.
  `python tools/obb/artifacts.py --check` rebuilds the table for reviewers.

- The cadence table is now checked against a shipped source manifest, not just itself:
  `content/native/source_manifest.json` records, per resolved level, the archive name,
  document, aligned slot, payload digests and the five values as decoded. A row whose
  `initial_delay` was edited to 0.25 is rejected ("carries values the archive does not"),
  a sixty-four character non-hex digest no longer passes as a pin, and the manifest must
  name the same archive, slot, offset and payload as the entrypoint.
- A reached dropper no longer ends the question: if an edge that could still select one
  (a dropper target or the same alias) is unresolved or ambiguous, the row reports
  `ambiguous` instead of `resolved`. A blocked actor or prop link still leaves a resolved
  row alone, which the shipped tables depend on.

- Sun cadence provenance is enforced end to end: each row must name the document its
  entrypoint pinned, repeat that slot digest, and point at the dropper the archive
  declares. A walked chain with no dropper, an unwalkable chain, and two same-name
  candidates are now four separate states instead of one silent "declares none".
- An unresolved, ambiguous, missing or self-contradictory cadence no longer counts as
  implemented evidence: `inspectLevelSupport` reports `sun-cadence:*` and withholds
  mechanism, and `Battle` keeps the shipped `base 5 / max 3` pair verbatim instead of
  clamping it into a five second dropper.
- Sky sun follows the level's declared SunDropperProperties: 898 levels resolve to the shared
  LevelModules document, 910 conveyor/bowling levels declare none and stay dry, and
  lunarrainbowmarket_31 stays ambiguous; the sun_dropper contract now names the five
  counters the engine reads.
- Requirement file blocks must declare `archive-file`; an `aligned-slot` inner scope is
  no longer trusted as provenance for the payload.
- RTON charges a retained key copy before allocating it, so a budget that only covers the
  decoded text refuses instead of allocating first.
- Projectile contact uses one segment-entry parameter: a body the muzzle already overlaps
  is hit at 0 instead of being skipped, and ordering shares the same rule.
- Save publishing is serialised inside the process, so two overlapping renames no longer
  leave a delete-pending target that reports `sharing` with no holder.
- Numeric RTON references keep their UID as binary (`RTID(1.2.000000ff@S)`); nested
  arrays count a depth per level, so four arrays need depth 4.
- Requirement provenance binds the file block to the payload identity (offset, length,
  digest); a shifted or re-digested block reports `source-file:identity` and cannot
  raise mechanism.
- Requirements carry their own file provenance (offset, length, digest); a level
  without a trusted source or a matching archive entry cannot claim a module,
  even when the requirement only names implemented tags.
- Sky sun pays the shipped SunProducer50 amount (50); the invented `sky_sun_value`
  extra is gone, and the test asserts the shipped value instead of a level override.
- Wave extraction refuses to run without pinned blob/decoder digests, records
  the entry index in every pointer and keeps malformed items in full.
- Pea contact is measured at body edges and candidacy uses the same segment rule, so
  an unreachable body can neither absorb nor outrank a body the pea actually touches.
- RTON derived text now pays for itself: literal and unicode strings charge before the
  copy, `RTID(0)`/named/numeric references charge their rendered text, cached entries and
  every retained JSON copy charge again, and arrays check the node budget before
  reserving; the budget test decodes each positive fixture and asserts its value.
- A worker exception or a task copy failure now cancels the run, keeps the original
  message and joins what started instead of terminating the process; the concurrent
  save test starts both writers on a gate owned by the shared protocol.
- Thread startup now has one test protocol (	ests/support/thread_group.hpp): a
  creation failure cancels the gate, joins what started and returns a diagnostic
  instead of terminating the process; progress_test shares it.
- Wave extraction walks the level's declared modules before following links, resolves
  actions in the managing document and stamps owner/document/pointer on every edge and
  action; blob/decoder/entrypoint digests are verified before a run.
- RTON decoding charges a fixed budget (RtonLimits: 64 MiB file/span, 256 depth,
  1e6 items, 1e6 value nodes, 64 MiB expanded) instead of an eight-times policy;

ton_budget covers node, string, depth, container and file limits.
- Ordinary shots resolve the first contact on the tick's segment, so a zombie in front
  of the Zomboss takes the pea; module contracts are validated against a C++ registry
  so a JSON file cannot promote itself to implemented.
# 鏇存柊璁板綍
- Level entries now cross-check the archive path, package, source label and document
  index against the level and its requirement record; `entrypoint_trust` covers every
  contradiction, and a missing entrypoint table degrades without claiming mechanism.
- Wave extraction resolves managers through the level's own module declarations and
  actions through the package graph, keeping `planned_scanned`/`ambiguous`/`missing`
  explicit and preserving shipped row types; `wave_manager` stays data_only.
- A sharing failure on the save file now asks the restart manager who holds it and
  reports target plus holders; the intermittent production failure remains open.

- RTON decoding now charges every literal and recalled string against an
  eight-times-input budget, so a small document cannot expand into unbounded text;
  `rton_expansion_budget` covers the refusal and the benign case.
- Windows save replacement separates sharing from permission failures, the
  portability build compiles `save_failure_test` without `_WIN32`, thread startup
  has a bounded join path, and peas no longer damage a boss behind them.

## 鏈彂甯?

- 杞ㄩ亾鐢熸垚鍣ㄦ寜鍘熷瀵硅薄鏀跺彛锛圥03.4锛夛細妫嬬洏澶栬建閬撹鍏?`ignored` 骞朵涪寮冦€乣RailcarType` 鎸夊綊妗ｆ嫾鍐欐秷璐广€?
  澶?`RailcartProperties` 妯″潡鎸?module 绱㈠紩鍚堝苟锛沗railcart-layout` 闃诲 8鈫?锛宍initializable` 1,794鈫?,797銆?
  鏂板 `tools/obb/test_rail_layouts.py`锛? 椤癸級锛宍tools/obb` 鍏?41 椤癸紱`RowEnd=5`銆乣kongfu_51` 鐨?blade mech銆?
  `mausoleum_40` 鐨勮缂濇垬浠嶆寜璇佹嵁缂哄け淇濇寔闃诲锛堣 `docs/handoff/records/P03.4.md`锛夈€?
- 鍘熷娉㈡鎶藉彇锛圥03.6锛夛細`tools/obb/wave_layouts.py` 鐢熸垚 `content/native/waves.json`锛?,713 鍏筹級锛?
  璁板綍 135 鏉℃湭瑙ｆ瀽鍔ㄤ綔銆?,140 涓湭澶勭悊鍔ㄤ綔涓?781 涓兊灏稿埆鍚嶏紙寮曟搸宸茬煡 19锛夛紱`wave_manager` 鍚堝悓闄嶄负 `data_only`銆?
  鍏变韩閲嶈瘯绐楀彛鎻愰珮鍒?600脳5 ms锛屽苟鍦ㄦ敞閲婁腑鍐欐槑杩欐槸绛夊緟澶栭儴鎵弿鍙ユ焺銆?
- 妯″潡鑳藉姏鍚堝悓锛圥03.5锛夛細`tools/obb/module_contracts.py` 鐢熸垚 `content/native/capabilities.json`锛?15 涓爣绛撅細
  瀹炵幇 5 / 閮ㄥ垎 5 / 鏈疄鐜?105锛夛紝鍔犺浇鍣ㄦ嫆缁濇湭鐭ョ姸鎬佷笌銆屽０鏄庡疄鐜颁絾鏃?handler銆嶇殑鏉＄洰锛?
  `mechanism` 鏀圭敱鍚堝悓涓庡０鏄庡叡鍚屽垽瀹氾紝鍥犳浠?4 褰掗浂鈥斺€斻€岃兘寮€鎴樸€?,797 涓庛€屽師鐗堟ā鍧楀湪杩愯銆? 鍒嗗紑璁℃暟銆?
  鐢ㄤ緥瑙?`native/tests/module_contracts_test.cpp`锛岃褰曡 `docs/handoff/records/P03.5.md`銆?
- 鏂板鍏冲崱鍏ュ彛琛紙P03.3锛夛細`tools/obb/entrypoints.py` 鐢熸垚 `content/native/entrypoints.json`锛?
  1,809 鍏抽€愬叧缁戝畾 OBB 鏂囨。妲斤紙`aligned-slot` 鎽樿锛夈€佸師鍖呰矾寰勪笌閲婃斁鏍囩锛堝鍏?1,646 / 閲嶅缓 163锛夛紱
  寮曟搸鍔犺浇鏃舵牎楠?release/鎽樿/妲戒綅闀垮害骞朵笌 `level_requirements.json` 鐨?package銆佹憳瑕併€乷ffset 瀵归綈锛?
  `--audit-levels` 澧炲姞 `entrypoints` 璁℃暟锛屾柊澧?`level_entrypoints` 鐢ㄤ緥锛堝師鐢?22/22銆佹闈?29/29锛夈€?
- 瀛樻。鏇挎崲澶辫触鎸?sharing / permission 鍒嗙被锛氬彧鍦ㄥ叡浜啿绐佷笂鍋?40脳5 ms 閲嶈瘯锛屾潈闄愮被澶辫触绔嬪埢鎶?
  `kind=permission` 骞朵笉鍐嶇瓑寰咃紱`save_failure_test` 鐢ㄣ€屾棤 delete 鍏变韩鐨勮鑰呫€嶄笌銆屽彧璇荤洰鏍囥€嶄袱涓?
  纭畾鎬уす鍏疯鐩栵紝涓よ€呴兘楠岃瘉鍘熸。涓庢湭鐭ュ瓧娈典笉鍙橈紙P02.1锛夈€?
- 鏂板 `tools/obb/scope_report.py` 涓?`docs/evidence/scope-report.md`锛?,116 绡?RTON 鐨勫彲杈惧紩鐢ㄨ竟
  閫愭潯鎸夌姸鎬?浣滅敤鍩?鍒悕璁￠噺锛屽疄娴?234,055 鏉¤竟涓?2,070 鏉℃湭瑙ｆ瀽锛坄$ZombieProperties` 612銆?
  AwardConfig 566銆乵issing 366銆乤mbiguous 525锛夛紝寮曠敤鏂囨湰鍘熸牱淇濈暀锛圥03.1 璁￠噺閮ㄥ垎锛夈€?


- 棣栨壒妞嶇墿鏁板€兼敼鐢?OBB 鍑鸿揣鍩虹嚎锛氬悜鏃ヨ懙 32鈥?6 绉掍骇 50 闃冲厜锛坄sun_interval_min/max` + `Card::intervalMax`锛屼骇闃冲厜鑺傚鎸夊尯闂撮噰鏍凤級銆佽睂璞嗕激瀹?30 鈫?20锛坄PeaDefault`锛夈€佸湡璞嗛浄甯冮槻 14 鈫?15 绉掞紙`TimeUntilArmed`锛夈€傝瘉鎹笌瀵圭収琛ㄨ `docs/evidence/plant-numbers.md`銆俙first_battle` 涓?`recorded_battle_replay` 鐨勮剼鏈洖鏀惧湪鍚屼竴杞噸鏂扮敓鎴愬苟閫愬瓧鑺傞€氳繃锛宍seed_behaviors` 鐨勭伀鐐柇瑷€鏀逛负銆屾敞鍐岃〃璞岃眴浼ゅ 脳 `fire_multiplier`銆嶈€屼笉鍐嶇‖缂栫爜 60銆?

- RTON 瑙ｇ爜鍣ㄦ寜鐙珛瀹炵幇浜ゅ弶鏍稿閲嶅啓锛歚0x21/0x27/0x09/0x0b/0x11/0x13/0x41/0x47` 涓烘暣鏁?0銆乣0x23/0x43` 涓?0.0銆乣0x20` 鏈夌鍙?int32銆乣0x24/0x28/0x44/0x48` 鏃犵鍙?varint銆乣0x25/0x29/0x45/0x49` ZigZag銆乣0x84` 涓虹┖寮曠敤 `RTID(0)`銆乣0x83` 涓夌寮曠敤鍒嗗紑琛ㄧず锛沗tools/obb/test_rton_decode.py` 鍏釜澶瑰叿閫氳繃锛宍tools/obb/compare_rton.py` 瀵?2,116 绡囨枃妗ｆ瘮瀵?mismatched 0锛堟鍓?1,817 绡囦笉鍚岋級銆?
- 鍏冲崱闇€姹傝〃鏀逛负璁板綍瀵归綈妲戒綅鏉ユ簮锛歚source.offset/length/sha256` 涓?`payload_length/payload_sha256` 鍒嗙锛宍hash_scope` 鍥哄畾涓?`aligned-slot`锛汣++ 渚ф嫆缁濈己 `source`銆侀潪 aligned-slot 鎴栨憳瑕侀潪 64 浣嶅崄鍏繘鍒剁殑璁板綍銆傛ā鍧楀紩鐢ㄥ睍寮€ `LevelDefinition.Modules` 鐨勬湰鍖呫€乣LevelModules` 鍏变韩琛ㄤ笌鍏ㄥ簱鍒悕锛屽０鏄庢ā鍧楃敱 39 绫诲鑷?118 绫汇€?,805 鍏筹紝鏈В鏋愮殑 30 鏉″崟鐙繚鐣欍€傚洓鎬侀殢涔嬪彉涓?parsed 1,809 / initializable 1,802 / mechanism 4 / compared 0锛屾棫鐨?585 涓?1,753 浣滃簾銆?
- 鐢ㄤ慨姝ｅ悗鐨勮В鐮佸櫒閲嶇敓鎴愪笁涓?sidecar锛歚railcarts.json` 鐨?`cowboy_12` 鎭㈠ 7 鍙拌溅 7 娈佃建閬擄紙鍚垪 0锛夛紝`kongfu_35` 鍚岃ˉ锛沗bosses.json` 鏈?9 鏉¤鐩栧眰鍙樺寲锛堝 `frontyard_67` 鐨?idle 鐢?1.0 鍙樺洖 0.0锛夛紱`vases.json` 浠嶄负 40 涓竷灞€锛屽洓涓綉鏍煎啿绐佷繚鎸侀樆濉炪€?
- 鏂板 `docs/evidence/rton-semantics.md`銆乣docs/evidence/plant-numbers.md` 涓?`docs/evidence/plant-defaults.json`锛氳褰曟爣绛捐涔夈€佸鐜板懡浠ゃ€佽В鏋愬櫒鎸囩汗锛屼互鍙婂洓绉嶅垵濮嬫鐗╃殑鍑鸿揣鍩虹嚎涓庢敞鍐岃〃宸紓锛堝垏鎹㈣繍琛屽€奸渶瑕佽繛鍚屽洖鏀句竴骞堕噸褰曪級銆?
- 瀛樻。鏇挎崲鍦?Windows 涓婇噸璇曢绠楁彁楂樺埌 200脳5 ms锛堢梾姣掓壂鎻?澶囦唤浠ｇ悊浼氱煭鏆傚崰鐢ㄥ垰鍐欏叆鐨勬枃浠讹級锛宍progress_test` 鐨勫弻绾跨▼鍐欏叆涓嶅啀鍋跺彂 `Access is denied`锛屼篃涓嶅啀鍥犲紓甯搁€冨嚭 `std::thread` 瑙﹀彂 terminate銆?


- 鏂板鍚岀増鍙岃В鐮佸櫒鏁版嵁鏍稿锛氳嚜鍒惰В鏋愰摼 1817/2116 鏂囨。瀛樺湪璇箟宸紓锛岄渶姹傝〃鎽樿瑕嗙洊閿欒鑼冨洿锛岄儴鍒嗘淳鐢熼厤缃渶閲嶅缓銆傚師濮?APK/OBB 鏍￠獙鍙婄嫭绔嬪鍑哄凡纭锛涙湰娆″彧淇鏂囨。鍜岃鍒掞紝鏈慨鏀硅В鐮佸櫒瀹炵幇鎴栫敓浜ф暟鎹€傝瑙乕鏁版嵁鏍稿鍙婂伐鍏?淇℃伅鐩樼偣](docs/audits/2026-11-11-data-crosscheck.md)銆?

- 绗笁杞鏍革細棣栨閫昏緫 13/14锛岃繘搴︽祴璇曚竴娆℃棤璇婃柇寮傚父閫€鍑猴紝鍗曢」杩炵画 5 娆￠€氳繃浣嗗師鍥犳湭瀹氾紱妗岄潰 21/21銆傚鍔卞崱閫夋嫨銆佸鍒跺崰浣嶅強鑻ュ共鏃у弽渚嬪凡淇紝鏂板彂鐜版潵婧愮Щ闄ゅ悗缁х画鍙戝皠涓庢暣琛岃法鎺掍激瀹?Boss銆傝瑙乕鏈€鏂板鏍竇(docs/audits/2026-11-11-native-third-audit.md)鍜孾瀹炴柦璁″垝](docs/superpowers/plans/2026-11-11-post-third-audit-plan.md)銆?
- 鍙剁豢绱犺瘉鎹垎灞傦細鏂板鎸夊嚭璐ч厤缃┍鍔ㄧ殑璞岃眴杩炲彂鐢ㄤ緥锛宍delay_ticks` 涓庢簮闆?92 甯ф爣娉ㄤ负鏈獙璇?
- 鏂板 `content/native/level_requirements.json`锛?,809 鍏崇殑鍖呰矾寰勩€佹枃妗ｆ憳瑕佷笌妯″潡闇€姹傦級锛宍mechanism` 鐢遍渶姹備笌宸插疄鐜版ā鍧楀叡鍚屽喅瀹氾細1,753 鈫?585
- 缃愬瓙甯冨眬涓嶅啀闈欓粯鍒囩墖锛氬唴瀹瑰浜庣綉鏍肩殑 4 涓璁炬敼涓烘樉寮忛樆濉炲苟鍐欏叆鎶ュ憡锛屽彲寮€灞€ 1,806 鈫?1,802

- 绗簩杞鏍革細鍏蜂綋淇浜嗘鐗╂樉绀鸿秺鐣屻€佸疄闄呭叧鍗¤繘搴︺€佷袱涓ā寮忔彁鍓嶅垽鑳滃強 ID 鍒嗛厤涓嶄竴鑷达紱閫昏緫 13/13銆佹闈?19/19 閫氳繃锛屽叾浣欓儴鍒嗕慨澶嶉」璇﹁[绗簩杞姤鍛奭(docs/audits/2026-11-11-native-reaudit.md)銆?
- 鐭胯溅鎸夊悓鍒椾笖鍖呭惈鍘熷琛屽彿鐨勮建閬撴鍖归厤锛宍cowboy_12` 鍒?5 鐨勪袱鍙拌溅涓嶅啀閮藉仠鍒颁笂灞?
- 杩炲彂鎸?`burst_interval` 閫愬彂鎺掗槦锛坄PendingShot` + `projectile_spawned`锛夛紝gatling 鍥涘彂闂撮殧 6 tick
- 鍙嬫柟鍗峰績鑿滃彲閫氳繃浼炲彾锛涙晫鏂规姏灏勫畬鏁存祦绋嬩粛寰呭疄鐜般€傞偦鎺掓ū妗冨彲浼ゅ Zomboss锛涙暣琛屾敾鍑荤殑璺ㄦ帓鍒ゅ畾浠嶉渶淇銆?
- 濂栧姳鍗℃敼涓虹帺瀹惰矾寰勶細`canSelectCard` 涓庣晫闈?`pickCard` 鍏辩敤涓€涓垽瀹氾紝鐮寸綈鍚庣偣鍑诲崱鐗屽嵆鍙寔鏈夊苟钀藉湴锛岃惤鍦版垚鍔熸墠娑堣€楀鍔憋紙R01锛?
- 妫嬬洏鍙斁缃鍒欑粺涓€涓?`isPlantCellAvailable`锛氳竟鐣屻€佹棦鏈夋鐗┿€佹湭寮€缃愪笌 Zomboss 淇濈暀鍒楀绉嶅瓙鍜屽鍒堕浄涓€鑷达紙R07锛?
- PAM 鏍囩涓庝簨浠跺凡瑙ｇ爜锛涙簮闆?92 tick 鐨勭帺娉曟仮澶嶈竟鐣屻€佸皠鎵?PF_on 鍑鸿揣寤惰繜浠嶅緟鏍稿疄锛屼笉鑳戒粎鎹抚琛ㄥ甯冩椂搴忛棴鍚堛€?

- 灏勬墜宸叉湁澶氳銆佸噺閫熴€佺┛閫忓強澶氬脊浣撳熀纭€瀹炵幇锛岀伀鐐寜 `fire_multiplier` 鐢熸晥锛涜繛鍙戦棿闅斾笌鍙嬫柟璇嫤宸蹭慨锛屽彂灏勯槦鍒楃敓鍛藉懆鏈熷拰鏁屾柟鎶涘皠浠嶅緟琛ラ綈銆?
- 鐮哥綈鏁版嵁澧炲姞 `origin` 鏇夸唬鏍囪鍙?`plantfood`/`sun` 鏀堕泦鐗╋紱浠嶆湁鍥涘鎴柇鍜岃涓烘浛韬紝涓嶆瀯鎴愬畬鏁村師鐗堝唴瀹逛繚鐣欍€?
- Boss 鍙敜鏃跺簭锛氭寜 `spawn_delay` 鍏ラ槦銆乣fall_time` 璁拌处銆佸埌鏈熻惤鍦帮紱`reserved_columns` 绂佹绉嶆銆侀樁娈垫帹杩涗娇鐢?`stun_time`銆?
- 鏂板 10 鍏宠建閬撹鐩栧眰锛屽叾涓?7 鍏充负鍥為€€甯冨眬锛涘悓鍒楀娈靛尮閰嶃€佽浇妞嶇墿鍜岀帺瀹剁Щ鍔ㄥ皻鏈畬鎴愶紝鑷姩纰惧帇浠嶄负涓存椂瑙勫垯銆?

鏈妭涓哄紑鍙戝師鍨嬪彉鏇磋褰曪紝灏氭湭杈惧埌鍚岀増澶嶅埢楠屾敹銆備互绗簩杞姤鍛婂尯鍒嗗凡淇鍜屽緟淇」鐩紱鍙紑灞€鍙婃満鍒跺瓧娈电殑鍘熷璁℃暟閮戒笉鑳界洿鎺ュ綋浣滃鍒诲畬鎴愮巼銆?

- 鍘熺敓瀹㈡埛绔姞鍏ュ洓绉嶅垵濮嬫鐗╃殑鍙剁豢绱犲熀纭€瀹炵幇锛氬悜鏃ヨ懙涓夋鍏?150 闃冲厜銆佽睂璞嗗皠鎵?60 鍙戝脊骞曘€佸潥鏋?8000 鎶ょ浘鍒锋柊銆佸湡璞嗛浄鍒嗚澶嶅埗锛涘皠鎵嬪惎鍔ㄧ瓑寰呬笌婧愰浄缁撴潫杈圭晫浠嶅緟鏍″噯銆?
- 鍘熺敓鎴樻枟鐣岄潰鏂板鍙剁豢绱犳寜閽笌 `F` 蹇嵎閿€佺洰鏍囬€夋嫨鎻愮ず锛沗--replay-first` 鏀寔 `apply_plantfood`銆?
- 鏂板 `starter_plantfood` 涓庢暣灞€ `battle` 鍥炴斁澶瑰叿锛宍recorded_battle_replay` 閫愬瓧鑺傛牎楠屼簨浠舵祦銆?
- 鏂板 `--audit-levels` 涓?`level_support` 娴嬭瘯锛?,809 鍏充腑 1,806 鍏冲彲鐩存帴寮€灞€锛屽叾浣欎粎鍓?3 鍏崇己鍘熷鏁版嵁锛堟棤闄愮牳缃?1銆佹棤闃舵琛?Boss 1銆佺己 Boss 妯″潡 1锛夈€?
- 鍘熺敓寮曟搸鎺ヨ繛鏀寔鎶涘皠锛坄lob`锛夈€佸湴鍒猴紙`spike`锛夈€佸洖鏃嬮晼锛坄boomerang`锛夈€佷竴娆℃€х垎鐮达紙`instant`锛夈€佸晝鍜紙`chomp`锛夈€佸柗闆撅紙`fume`锛変笌澧炵泭锛坄support`锛岃睂璞嗙┛杩囩伀鐐爲妗╁悗浼ゅ缈诲€嶏級涓冪被绉嶅瓙琛屼负锛屽疄鐜板鏅氬叧鍗′笉缁欏ぉ绌洪槼鍏夌殑瑙勫垯锛屽苟鎺ュ叆鐭胯溅杞紙`extra.minecarts` 鎸囧畾鐨勮鐢熸垚鍙線杩旂⒕鍘嬬殑鐭胯溅锛夛紝鍙紑灞€鍏冲崱鐢?257 澧炶嚦 1,693銆?
- 鏂板 `seed_behaviors` 娴嬭瘯锛岄€愬抚鏍￠獙鎶涘皠璧烽/钀藉湴闂撮殧銆佸湴鍒鸿妭濂忋€佸洖鏃嬮晼寰€杩斿弻娆″懡涓€佺垎鐮磋寖鍥翠笌娑堣€椼€佸晝鍜寖鍥淬€佸柗闆鹃棿闅斾互鍙婂鏅氶槼鍏夎鍒欍€?
- 鏂板 `--play-level <content> <level id>`锛屽彲鐩存帴寮€浠绘剰鍏冲崱锛涚瀛愰€夋嫨鐣岄潰鏄剧ず璇ュ叧鐨勪笘鐣屼笌澶╂暟锛屾垬鏂楃敾闈负甯﹁建閬撶殑鍏冲崱缁樺埗鐭胯溅銆?
- `--replay-first` 鐨勮緭鍏ヨ剼鏈敮鎸?`level` 瀛楁锛堢己鐪?`frontyard_1`锛夛紱鏂板 `rail_battle_replay` 涓?`rail_level_frame`锛岀敤 `cowboy_6` 瑕嗙洊鐭胯溅杞ㄧ殑鍥炴斁涓庨甯ф覆鏌撱€?
- 鐮哥綈瀛愭ā寮忓紩鎿庡氨缁細`Battle::Vase`銆乣breakVase`銆佺綈涓瀛愬厤闃冲厜绉嶆銆乣vase_broken` 浜嬩欢銆佺晫闈㈢粯鍒朵笌鐐瑰嚮銆佸洖鏀惧姩浣?`break_vase`锛沗content/native/vases.json` 鐢?`tools/generate_vase_layouts.py` 浠庡師濮?RTON 鐨?`VaseBreakerPresetProperties` 鐢熸垚锛堢綉鏍笺€佹帓闄ゆ牸銆佺綈鍐呭锛夛紝42 鍏宠浆涓哄彲寮€灞€锛屽彲寮€灞€鎬绘暟 257 鈫?1,737銆?
- Boss 妯″紡寮曟搸灏辩华锛歚Battle::Boss` 鐘舵€佹満鎸夐樁娈垫帹杩涜閲忥紝鎸?`idle_min/idle_max` 闂撮殧鍙敜鍍靛案锛宍boss_spawned`/`boss_stage`/`boss_summoned`/`boss_damaged`/`boss_defeated` 浜嬩欢锛涘嚮璐?Zomboss 鍗抽€氬叧銆俙content/native/bosses.json` 鐢?`tools/generate_boss_configs.py` 浠?RTON 鐨?`ZombossBattleModuleProperties`銆乣ZombieZombossMech*GoonProps` 涓庡彫鍞ゅ姩浣滅敓鎴愶紙闃舵琛€閲忋€佸姩鐢婚€熺巼銆佺湬鏅曘€佸彫鍞ゆ潈閲嶄笌鍍靛案姹狅級锛?9 鍏宠浆涓哄彲寮€灞€锛屾€绘暟 1,693 鈫?1,806銆傜晫闈㈢粯鍒?Zomboss 涓庤鏉★紝鏂板 `boss_level_frame` 棣栧抚鐢ㄤ緥銆?
- 淇 Windows 涓婂苟鍙戝啓妗ｆ椂浠ユ浛鎹㈡柟寮忓彂甯冨瓨妗ｅけ璐ョ殑闂锛坄MoveFileExW` + 涓存椂鍏变韩鍐茬獊閲嶈瘯锛夈€?
- 淇妞嶇墿缁樺埗鎸夊洓绫荤储寮曞彇鑹茬殑闂锛氭敼涓哄崄涓€绫诲畬鏁存槧灏勶紝鍗＄粍涓嶄互鍚戞棩钁靛紑澶翠篃涓嶄細瓒婄晫锛涙柊澧?`plant_render_smoke` 娓叉煋鍏ㄩ儴鍗佷竴绫绘鐗╁苟鐣欏瓨瀵圭収甯с€傚崱缁勮秴杩囧洓寮犳椂绉嶅瓙鏉¤嚜鍔ㄦ敹鎴愪袱琛屻€?
- 鏂板 `recordBattleWin(path, world, oneBasedLevelIndex)`锛氶€氬叧鍐欏叆鍏朵笘鐣屼笌鍏冲崱搴忓彿瀵瑰簲鐨勯敭锛坄world:zeroBasedIndex`锛夛紝鐣岄潰鏀圭敤瀹為檯 `LevelDefinition` 韬唤锛涘苟鍙戝啓妗ｅ姞杩涚▼鍐呬簰鏂ワ紝閲嶅閫氬叧涓嶉噸澶嶈璐︺€傛柊澧?`level_progress` 娴嬭瘯瑕嗙洊璺ㄤ笘鐣岄敭銆佸箓绛夈€佸鍏ヤ繚鐣欐湭鐭ュ瓧娈点€佸彂甯冨け璐ヤ笌骞跺彂銆?
- 淇妯″紡鑳滆礋缁撶畻锛氭尝娆℃竻绌轰笉鍐嶇洿鎺ュ垽鑳滐紝浠嶅湪鍦虹殑 Zomboss 涓庢湭寮€鍚殑缃愬瓙閮戒細闃绘缁撶畻锛涚牳缃愬叧涓嶅啀杩愯鍗犱綅鐨勬櫘閫氭尝娆°€?
- 缃愬瓙鍙彂鏀惧崱缁勯噷娌℃湁鐨勬鐗╋細寮€缃愬悗琛ュ缓瀵瑰簲绉嶅瓙鍗″苟鍙?`card_added`锛屽厤璐圭瀛愬彲鐩存帴绉嶆涓斾笉鎵ｉ槼鍏夛紱鏈紑鍚殑缃愬瓙鍗犳嵁鏍间綅锛屼笉鑳藉湪鍏朵笂绉嶆銆傛柊澧?`mode_objectives` 娴嬭瘯瑕嗙洊涓婅堪涓夌被鎺㈤拡銆?
- 鍙剁豢绱犳椂鏈鸿瘉鎹〃 `docs/evidence/plantfood-timing.md`锛氶€愭潯鏍囨敞鍝簺鏁板€兼湁鎺㈤拡鏃ュ織鏀拺銆佸摢浜涗粛鏄亣璁撅紱灏勬墜鏂板 `delay_ticks`锛圥F_on 绛夊緟锛岀己鐪?0锛夊苟鐢?`starter_plantfood` 鏂扮敤渚嬮獙璇侀鍙戣鎺ㄨ繜涓旀暣寮瑰專浠嶆墦婊★紱鐭块浄 `food_duration_ticks` 92 甯т繚鐣欎负寰呰瘉鍋囪锛屽厛琛?PAM 浜嬩欢鍧楄В鐮佸啀鏀广€?

## 26.10.1 (2026-11-10)

- 涓栫晫鍦板浘閲嶅埗涓虹湡瀹?SHUTTLE 椋庢牸鐨勭數褰辨劅杞挱锛氬绌恒€佷腑澶矝銆侀毦搴﹁荆妞掋€佸叧鍗℃皵娉°€侀挜鍖欒В閿併€?
- 鍟嗗簵鎸夌湡瀹炴埅鍥鹃噸缁橈細濂剁櫧澶у崱銆佸僵鑹叉爣棰樻潯銆佽摑鑹蹭环鏍兼潯銆?85 浠跺晢鍝佸垎 4 绫汇€?
- 鍥鹃壌鏀逛负娣辫摑绉嶅瓙鍖呯綉鏍?+ 缁胯壊鏍囬璇︽儏鏉°€?
- 浠?OBB Wwise 闊虫晥搴撹繕鍘?21 棣栫湡瀹?SHUTTLE 闊充箰骞舵帴鍏ュ搴斾笘鐣屻€?
- 瀹屾暣 26 涓栫晫 / 1809 鍏?/ 147 妞嶇墿 / 55 鍍靛案 / 85 铻嶅悎 / 26 Boss / 鑺卞洯 2.0銆?
- 淇鎵撳寘鐗堝姩鎬佸鍏ュ鑷寸殑鍚姩澶辫触锛坄--collect-submodules game` + `crash.log`锛夈€?
- Windows 瀹夎绋嬪簭銆佸厤瀹夎鍖呫€乵acOS 閫氱敤鍖呴噸鏂版瀯寤恒€?

