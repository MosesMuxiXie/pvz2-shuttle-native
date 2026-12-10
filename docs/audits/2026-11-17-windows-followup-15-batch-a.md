# 第十五轮批次A（Task 3 + Task 2 + Task 4 前四项）闭合记录

Date: 2026-11-17
Plan: [2026-11-17-windows-validation-followup-15.md](../superpowers/plans/2026-11-17-windows-validation-followup-15.md)
Audit under repair: [2026-11-17-windows-verification-15.md](2026-11-17-windows-verification-15.md)

本轮只处理审计第15轮列出的四项P2缺陷与对照记录纠错，不重写已经验证过的入口字节锚、ZIP路径族、按ID启动命令。

## 变更清单

| 文件 | 字节 | SHA256 |
| --- | --- | --- |
| `tools/obb/sun_droppers.py` | 21120 | `c9ee088089b65f81d3e999d76e2cf37ee090939c4ce402655bad6d1b97e59c9a` |
| `tools/obb/source_validation.py` | 31573 | `147a0d3d6baabb0369ba1f8b1ac8e765b717bc1866c5b8715a8c4600eb9a1c6f` |
| `tools/obb/content_version.py` | 16658 | `92010db6a9ad4bd812680ce8d18463f194c7e2a23ae06d350aacb9d11ff5ab7e` |
| `tools/obb/test_sun_droppers.py` | 23123 | `4b46086eb6fa7b6b48642e19efe49a611554ac329f1ec620667079cb45535dd0` |
| `tools/obb/test_source_validation.py` | 22592 | `7594638b48350c1b1c2f2411acdb7f9ec847396c41868f2bc208bf7097fc7cd7` |
| `tools/obb/test_content_version.py` | 14094 | `dbf9fbf912bad15d58a993325e094f52724cab09d653890e6ec2e90e16f0738f` |
| `native/tests/start_contract_test.cpp` | 9089 | `9fdc6539e397781c367abb37439c6818c7c159e58961964d3def8cedebf2e6bc` |
| `docs/evidence/content-current.json` | 3054 | `83e8d4697670ed86fc959197398ed5a8ae9884ce8ceae9b5cffd018f7f1f1754` |
| `docs/audits/2026-11-17-compared-frontyard-5.json` | 8506 | `762e5fef6692ad914018a97d09a67f658f5d5dd8ffff38e3d781cb3371b4a134` |
| `docs/audits/2026-11-17-b1-entry-attribution.md` | 4787 | `740f5880f258f93673acb6e48105525982951ed64f7b0c4b434e97b085b432e9` |
| `docs/audits/2026-11-17-task3-semantics-f1c521f6ba1a.json` | 1881 | `f1c521f6ba1a251d45f02c579d2f2f24936a830aa3f5c3f02c2ecb0fba10259d` |

生成物（`content/native/sun_droppers.json` `e82c7bcd…`、`content/native/source_manifest.json` `65616e29…`、`native/src/canonical_sources.hpp`）逐字节未变，因此没有重写编译锚，也没有新建C++信任基线。

## Task 3 缺陷一：wrapper 传递可达性（W12-03）

RED：`build/audit/probe_wrapper.py`。Level.Modules 同时引用 `Direct@CurrentLevel` 与 `Wrapper@CurrentLevel`；LevelModules 文档里两个同名 `ModuleWrapper` 各包一个太阳。旧实现返回 `resolved`（droppers=1），而可达太阳有两个；删掉一个 wrapper 才变 `ambiguous`。

根因：`package_graph.module_graph` 只沿 `resolved` 边展开，故 ambiguous wrapper 的内部引用根本不进边表；`sun_relevant` 只按 `declared["ModuleWrapper"]` 判类型。

GREEN：`status_of(droppers, edges, *, declared, graph)` 新增必需 `graph`；`sun_relevant` 先探目标对象内容（`object_carries_sun` 沿 `graph.resolve` 走 objdata 引用，带 memo 与 cycle 检测），再查声明类型尾漏。三种对照：wrapper→太阳=ambiguous 且保留 `Wrapper` 证据；wrapper→割草机=resolved；自引用 wrapper 因 `cycle_hits`=ambiguous。生成器、`source_validation.rebuild`、测试共用这一入口。

语料核对：`build/audit/regen15` 重生成 860/546/236/167，与已发布表逐行一致（0 状态差异），`sun_droppers.json` 仍 `e82c7bcd…`，故不重写已发布表。

## Task 3 缺陷二：输入 schema 不完整

RED：`manifest` 首行 `id=[]` 抛 `TypeError` 且不给 JSON；`candidates=[null]` 抛 `AttributeError`。

GREEN：`row_problem(rows, required, kind, integers=(), tokens=(), texts=())` —— `tokens` 接受 id 或非空 id 列表，`texts` 要求非空字符串；manifest 行校验 `tokens=("id",)`、`texts=("archive_path",)`，entry 表与 ledger 行校验 `texts=("id",)`，ledger 另查 `candidates` 全为 id。所有索引、casefold、`candidate.get` 之前先验类型，结构错误只报 `complete=false/errors`，CLI 保持非 0 且 stdout 仍是可解析 JSON。

一条错误检查被移除：曾加入"payload 必须在 slot 内"，实测 manifest 的 `offset` 是档案绝对偏移而非 slot 偏移，误伤 23 个用例后删除并在测试中保留原语义。

## Task 3 缺陷三/四：报告身份与历史可覆写

RED：复制真实归因报告，把 `inputs` 摘要全改 0 / 指向不存在文件 / 非 SHA，旧实现 `errors=0`；`build(previous)` 同 files 的 unattributed 条目会被 clear/update，旧 utc 与摘要被替换，`previous` 本身被改。

GREEN：
- `material_problems(root, report_relative, materials, label, verb)`：报告点名的每个路径必须存在、是 64 位小写 SHA、且与文件实际字节相符；`inputs` 每次都核，`changed` 按需核（被替代的历史条目只核 inputs 与报告自身摘要）。
- verified 条目必须有 `verified_by_sha256`；缺摘要报"predates verified_by_sha256 and needs migration"警告，非 SHA 报错，摘要不符报"is not the bytes this entry was signed against"。
- `build()` 用 `copy.deepcopy` 追加，绝不修改 `previous`；无变化时幂等。
- 已有归因报告里 `test_content_version.py` 摘要与当前工作树不符：追溯为签名之后又改了该文件，因此按新合同生成 `docs/audits/2026-11-17-task3-semantics-f1c521f6ba1a.json`（文件名含自身摘要前12位）重签，`content_at_selection` 未被改写。

## Task 2：按ID启动合同的负例覆盖

`native/tests/start_contract_test.cpp` 新增内存 Catalog 负例（不改内容树）：移除 entry ⇒ missing 且仅一条理由；移除 requirement ⇒ missing；`trustedSource=false` ⇒ untrusted 且理由逐字保留 `fixture: the file block is not trusted`；`package="pkg_elsewhere"` ⇒ 理由含 `source-entry:package`；`slotDigest=string(64,'0')` ⇒ 含 `source-entry:slot`；`carnival_79` 仍 unplayable 且理由非空。

CLI：`no_such_entry_13` ⇒ missing、exit 1；`carnival_79` ⇒ unplayable、理由 `railcart-layout`、document 715、`FOURTHANNIVERSARY18.RTON`、exit 1；`frontyard_5` ⇒ supported、exit 0。

消费验证摘要：`PvZ2SHUTTLE.exe` `774a0015b1af60c0a1d24ff5fe65f9b5c824ac7a06ba8dd59c838a50420c096b`；`content/levels/frontyard_5.json` `a55de286fb824b8c485aaa1fe75a79669cf924b6aa459fd2b41118f5d3cc27b3`；`content/native/entrypoints.json` `a6ead735…`。

## Task 4（前四项）：对照记录纠错

`entry_identity` 由 `match` 降为 `unverified`（显示标题不是入口身份）；第五张卡改为 `cabbagepult 100` 并撤销第14轮的冰莴苣识别；埃及地图/选卡与 YourHouse5 战斗拆成两个 scene（豌豆 75 vs 100，无同源证据）；计数按比较项自动重算为 **3 match / 3 mismatch / 3 unverified**；`metric` 显示 `compared_attempts 1 / compared_accepted 0`。所有原值写入 `revisions[0]`，原文未被覆盖。B1 文档同步更正。

## 回归

| 项 | 结果 |
| --- | --- |
| OBB 全套（`discover -s tools/obb`，uv+zstandard） | 158 tests OK（349.083s；基线149 +3 sun_droppers +2 source_validation +4 content_version） |
| dev 工具全套 | 49 tests OK（27.175s） |
| 真实 full 校验（1809/900，审阅锚） | `complete True`、`errors 0`、entries 1809、droppers 900、states 860/546/236/167 |
| 协调交换反例 | 仍拒绝：`16a31836… is not a6ead735…` |
| `artifacts.py --check` | 1832 files match |
| C++ 信任回归 | 6/6 通过（45.56s） |
| `start_contract` | 通过（1.96s），含新负例 |

## 仍未闭合

- B1：尚未取得从加载前到结算/重开的连续取证；首帧初始太阳、真实跳关对话框、doc2040 的实际加载仍无直接证据。
- B2：首个同入口完整对照（规则/声画/输赢/奖励/保存重启）未开始，`mechanism`/`compared` 通过数保持 0。
- 对照记录里的 `graveyard_tileset` 仍是 mismatch：原生渲染尚未绘制本关草坪、墓碑与卡牌美术。
