# 2026-11-17 Windows 跟进 16 — 批次 A（Task 3A–3D）证据

计划：`docs/superpowers/plans/2026-11-17-windows-validation-followup-16.md`
基线身份：APK 26.10.1/460 `0b7a281f…`、data 460.9 `93d92e78…`、core 460.10 `fda2f09c…`
本轮只改来源合同工具与证据；未改 `content/native/*` 数据、未改 C++ 源码、未提交。

## 改动

| 文件 | 字节 | sha256（前16） |
| --- | --- | --- |
| `tools/obb/sun_droppers.py` | 23221 | `4cf59c94aa153b69` |
| `tools/obb/source_validation.py` | 37106 | `30db7cae302f7be5` |
| `tools/obb/test_source_validation.py` | 26120 | `31d24963996b4fed` |
| `tools/obb/content_version.py` | 20859 | `c872e38498fbd4eb` |
| `tools/obb/test_content_version.py` | 21172 | `bba0bb478df2c424` |
| `docs/evidence/content-current.json` | 5380 | `f82ce315910c4b15` |
| `docs/audits/2026-11-17-task3-semantics-7bbe32a82f51.json` | 2507 | `7bbe32a82f5189f7` |

## 3A 递归歧义

- RED：`test_an_unknown_scope_wrapper_is_judged_by_its_declarations` 先失败 `'resolved' != 'ambiguous'`；此前两条构造（歧义 Outer、resolved Outer + 歧义 Inner）当时即为 green，保留为正例。
- GREEN：`carries_sun_anyway` 对未走查的别名先看声明，只对 `ModuleWrapper` 声明下钻；探测走 `object_carries_sun(..., speculative=True)`，speculative 结果不写 memo、不计 `cycle_hits`，显式循环仍返回 ambiguous 并带指针。
- 生成/重建共用一个入口：`status_of(droppers, edges, *, declared, graph)`，`source_validation.rebuild` 与 `sun_droppers.main()` 都传同一 `declared` 表与同一 `graph`。
- 临时重生成 `build/audit/regen16/`：`ambiguous=167 no_dropper_declared=546 resolved=860 unresolved=236`，与已发布表 **0 行不同**；未加 wrapper 限制的第一次尝试移动 11 行（`carnival_81, dino_52, frontyard_1/2/4/6/112/164, lunarrainbowmarket_49, modern_65, pirate_51`），证据指向 `Wave*` 别名回走到本关 dropper，判为自引用后撤回。

## 3B 生产表 schema

- RED：`Ran 37 tests ... FAILED (errors=4)` — `TypeError: unhashable type: 'list'`（ledger 状态统计）与 `AttributeError: 'NoneType' object has no attribute 'get'`（candidate 读取）。
- GREEN：`row_problem(..., names=())` 要求单名；`candidate_problem` 校验 `document`/`object` 非负整数、`pointer` 可解析、`values`/`kinds` 为对象；`dropper_problem`/`declared_problem` 按真实 ledger 字段校验（含 `targets`）。全部在解码、set/索引/casefold/split/get 之前。
- 每例同时跑 `verify()` 与 CLI：非 0 退出、stdout 可解析、`complete=false`。
- 结果：`Ran 37 tests in 1922.489s ... OK`。

## 3C 报告材料

- RED：只剩正确 `entrypoints` 输入的 report 仍被接受；历史 report 被拿今天的 manifest 摘要判错。
- GREEN：`REQUIRED_INPUTS` 强制 blob/decoder/entries/manifest/ledger 五角色；最新条目核活跃树，历史条目只核 `input_snapshots` 指向的冻结副本；缺映射/缺副本是迁移警告，副本摘要不符是错误。
- 签署：`build/audit/sign_task3c.py` 把五项输入复制到 `docs/evidence/snapshots/2026-11-17-task3c/`，报告按自身 SHA 命名。第一次签署曾就地改写第 15 轮条目，已恢复 `f1c521f6ba1a` 的 `verified_by`/`verified_by_sha256`，签署改为无条件追加。
- 现状：`errors 0`，一条迁移警告（第 15 轮报告无 `input_snapshots`），4 条历史全部保留。

## 3D 追加式历史

- RED：A→B→A 历史 `2 != 3`；`history` 含 null 时写入不报错且文件被重写。
- GREEN：`build()` 在写入前拒绝非列表 history 与任何非对象行；幂等只与同一文件集的最新条目比较；`write_record` 因此先抛出、原文件字节不变。

## 回归

| 检查 | 结果 |
| --- | --- |
| `test_source_validation.py` | `Ran 37 tests ... OK`（1922.489s） |
| `test_content_version.py` | `Ran 24 tests ... OK` |
| `tools/dev` 全套 | `Ran 49 tests ... OK`（27.786s） |
| 真实 full 校验 | `complete true`、1809 entries / 1809 slots / 1809 payloads / 900 droppers、`rebuilt_states == ledger_states == {860,546,236,167}` |
| `artifacts.py --check` | `1832 files match` |
| C++ 信任子集 | `100% tests passed, 0 failed out of 6`（48.52s） |
| OBB 全套 | Ran 169 tests in 1105.551s ... OK |

## 未闭合

- 第 15 轮报告仍缺 `input_snapshots`，保留迁移警告；不重签、不改其字节。
- `docs/audits/2026-11-17-compared-frontyard-5.json` 的入口身份、埃及场景经济差与首帧初始阳光仍按 Task 4 待办处理，本轮未改。
- 选卡开始控件仍未定位；`pick_start2` 只证明 5 张已选且仍有空槽。
