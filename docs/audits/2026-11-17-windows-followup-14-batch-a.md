# 第十四轮验证 · 批次A（Task 3：关闭剩余来源与版本合同）

日期：2026-11-17。工作树：`feature/native-client`（HEAD `abcca37`，未提交改动保留原样，未 reset/clean）。
参考身份不变：APK460 / data460.9 / core460.10；入口字节锚 `a6ead735…` 未动，期望值取自
`docs/evidence/active-reference.json`，不取自被测表。

## 结论

Task 3 的 7 项全部闭合：语义、错误契约、版本证据各自的 RED 都先看到旧行为，再用同一批用例转绿；
真实 full 正例仍是 1809 入口 / 900 dropper 且 `complete=true`，协调交换反例仍被拒。
四态词汇从 `898/546/226/139` 变为 `860/546/236/167`，变化可逐行解释（48 行，唯一变化字段是 `status`）。

## 变更表

| 文件 | 字节 | sha256（前16） |
| --- | --- | --- |
| `tools/obb/sun_droppers.py` | 17464 | `4e226bfa070ec927…` |
| `tools/obb/source_validation.py` | 30007 | `430ab7f69bf8245a…` |
| `tools/obb/test_sun_droppers.py` | 20200 | `2a60c38a37a2d90c…` |
| `tools/obb/test_source_validation.py` | 21180 | `736e740266a30373…` |
| `tools/obb/content_version.py` | 12294 | `ea3956262eec16a4…` |
| `tools/obb/test_content_version.py` | 8823 | `17aada22b36b7d07…` |
| `content/native/sun_droppers.json` | 906941 | `e82c7bcd0ae420c4…`（原 `b2ad2bcb…`） |
| `content/native/source_manifest.json` | 1451630 | `65616e29735be6ea…`（原 `6334e320…`） |
| `content/native/artifacts.json` | 327438 | `a0430f5503130e60…`（重生成） |
| `native/src/canonical_sources.hpp` | 556 | `e5abc8d97d971c58…`（重生成，仅常量） |
| `docs/evidence/sun-dropper-sources.json` | 8446087 | `e080a6b81cbb09fc…`（原 `3aefd572…`） |
| `docs/evidence/content-current.json` | 2933 | `e1f183118eb192e8…` |
| `docs/audits/2026-11-17-task3-semantics.json` | 2233 | `1bb2db574e03dff3…`（新归因报告） |

## 1–2 语义：未知类型不能算 resolved

RED（固定旧行为的方式）：`build/audit/find_divergence.py` 第一次用 1809 长度的手写 path 表喂
`V.rebuild()`，得到 1543 行假 `unresolved`（2116 份文档里有 1543 份拿不到归档身份）；改成
`V.archive_paths(<obb>, 2116)` 后 generator 与 rebuild 在 1809 行上 **0 差异** —— 说明第十轮报告的
generator/validator 分歧在这批 shipped 表上是潜在问题，不是当前结果差异，RED 必须换成更精确的最小用例：

* `probe_unindexed.py`：246 个 resolved 行含 `unindexed_scope` 边（全部 Zombie*/AwardConfig），
  一刀切“有未索引作用域就阻塞”会翻掉 246 行，被否。
* `probe_unknown_alias.py`：只有 **38** 个 resolved 行引用了 archive 根本没声明的别名
  （`ChooseLilypadsTip@LevelModules`，出现在 `chinesegarden_*`），这才是“无法证明目标类型不相关”的精确情形。

GREEN：`sun_droppers.declared_classes(documents)` 给出 archive 自己的 `{别名: 类型集合}` 词表，
`status_of(droppers, edges, *, declared)` 把 `declared` 设为必需关键字（缺了就 `TypeError`，不允许猜），
判定改为“已声明且不含太阳类型才可排除；未声明 = 类型未知 = 不能排除”。
`source_validation.rebuild()` 用同一张表调用同一函数，二者不再各有一套词汇。

用例：`test_an_undeclared_alias_is_not_excluded`（Dropper + `RTID(Ghost@NoSuchNamespace)`，Ghost 未声明
→ ambiguous 且带证据）、`test_a_declared_non_sun_alias_is_excluded`（同一 reference，Ghost 在别处声明为
`LawnMowerProperties` → resolved，证明排除是**基于类型**而不是基于拼写）、
`test_status_refuses_to_guess_without_the_declared_table`。

四态变化（1809 行逐行 diff）：48 行移动 = `resolved→ambiguous` 38 行 + `ambiguous→unresolved` 10 行
（例：`carnival_33`、`chinesegarden_1/2/4/5/11/39/48/54/57`）；移动行上唯一变化的字段是 `status`，
理由、reference、pointer 原样保留。改前副本在 `build/audit/pre14/`。

## 3–4 错误契约：坏输入报错、不抛栈

新 6 例（先红后绿，第一次 `Ran 25 … FAILED (errors=1)`）：缺 OBB、缺 blob、manifest 根是数组、
entries 表是数组、坏 RTON（缺 DONE）、压缩段损坏（翻转 blob 0x40–0x60）；另有“CLI 非 0 且 stdout 仍是
可解析 JSON”的端到端用例。

GREEN：`row_problem()` 在解析前校验根/行/必填字段/整数边界（bool 也不算计数）；
wrapper 只捕获 `(OSError, ValueError, struct.error, zlib.error, RtonError)` 并在报告里记成
`类型名: 消息`，`complete=false`，不吞 `Exception`。

## 5–6 版本证据：verified 必须带摘要报告

RED：`test_content_version.py` 16 例覆盖错 `recorded_for`、伪造历史摘要、历史条目改写选择快照、
非 sha256、未知 status、`verified_by=null`、`verified_by` 指向不匹配报告；
`test_writing_appends_and_never_rewrites_the_selection` 覆盖 `--write` 的“初始化 / 追加 / 拒绝重写选择”。

GREEN：`check()` 按“每个字段最新一条历史”判：最新条目必须描述当前工作树，未归因只在最新条目仍未归因时
warning；旧条目允许保留历史摘要。`report_problems()` 要求归因报告存在、schema 1、`baseline` 等于当前
reference id、`checks.complete is True`、钉住本次涉及字段的当前摘要、且记录 `inputs`。
`build(previous=…)` 继承历史并刷新同字段集的未归因条目；`write_record()` 在选择与 reference 不符时拒绝写入。

实际落地：`python tools/obb/content_version.py --write` → `2 drift record(s), appended 1 entry/entries`；
随后 `drift=[inventory,source_manifest,sun_droppers] errors=0 warnings=0`。
归因报告 `docs/audits/2026-11-17-task3-semantics.json` 记录 `content`（四摘要）、
`inputs`（blob/decoder/entries/manifest/ledger）、`changed`（6 个工具文件）、`checks.complete=true`。

派生差分解释：`artifacts.json` 的 11 条 `content/native/*` 行里，本轮只有 `sun_droppers.json`
（`b2ad2bcb…`→`e82c7bcd…`）和 `source_manifest.json`（`6334e320…`→`65616e29…`）变化，
其余 9 条（含 `entrypoints.json` = `a6ead735…`）与原始组一致；选择快照 `content_at_selection` 未被重签。

## 7 回归

| 检查 | 结果 |
| --- | --- |
| 真实 full 正例 | `complete=True entries=1809 droppers=900`，`rebuilt_states == ledger_states == {resolved 860, no_dropper_declared 546, unresolved 236, ambiguous 167}`，`errors=0` |
| 协调交换反例（entries+manifest+ledger 同时换 `beach_1`/`beach_10`） | 带审核锚：`complete=false`，`the entry table digest does not match the reviewed inventory: 16a31836… is not a6ead735…`；表自签时才会 `complete=true`（证明锚是承重的） |
| OBB 全套 | `Ran 149 tests in 237.851s` → `OK` |
| dev 工具 | `Ran 49 tests in 34.563s` → `OK` |
| 生成物 | `python tools/obb/artifacts.py --check` → `1832 files match` |
| C++ 信任回归 | `ctest -R content_trust|entrypoint_trust|requirement_trust|level_support|artifacts|catalog$|level_entrypoints` → `100% tests passed, 0 tests failed out of 7`（51.07s） |

环境注记：本机 `cmake --build` 仍会因进程环境里大小写重复的代理变量触发 `MSB6001`；构建前需
`[System.Environment]::SetEnvironmentVariable('no_proxy',$null)` 一类清理，并 `-- /nodeReuse:false`。

## 剩余差异与未闭合项

* Task 2 的 B1/B2（运行时入口归因、稳定入口 ID 启动/选择合同）未开始；`你的房子-第5天` 仍只是显示标题，
  `frontyard_5`/doc2040/YOURHOUSE5 仍只是静态候选。
* Task 4/5/6/7/8 的开放项原样保留；P14 正式安装验收未做；macOS 未验证。
* 进度口径未变：parsed 1809 / initializable 1797 / mechanism 0 / compared 0。本轮只关闭来源与版本合同，
  不改变机制/对照计数。
