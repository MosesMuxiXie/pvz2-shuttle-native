# 晚间审核后的第一批：可移植测试、能力合同统一、直射几何

> **实施记录与验收区别：** 本文保留实现时的自报结果。[2026-11-13 独立再审核](../../audits/2026-11-13-native-reaudit.md)已验证部分修复有效，但入口、波次、能力、线程及预算仍有负例未过；本文下方“已完成”不是任务整体签收。当前全套为26/26、33/33，后续按[剩余修复计划](../../superpowers/plans/2026-11-13-validation-followup.md)执行。

- task_id: Task 1 / Task 4 / Task 5（`docs/superpowers/plans/2026-11-12-post-handoff-audit-plan.md`）
- source_commit_or_working_tree_hash: `abcca37fde3fd06b01856779d43c65dc0885280c` + 未提交工作树
- reference_group: APK 26.10.1 + OBB 460.1

## Task 1（A04）：可移植分支与线程启动失败

- `native/tests/save_failure_test.cpp`：`readOnly` 原先只在 `_WIN32` 块内声明，块外仍参与保留检查。
  现在保留检查只遍历 `replaced` 列表——Win32 分支在替换成功后加入 `locked`/`readOnly`，
  非 Win32 分支自己写 `portable.json` 并加入列表。`/U_WIN32` 单文件编译（MSVC，`/std:c++20`）通过。
- 新增 `native/tests/thread_start_test.cpp`（CTest `thread_start`）：注入「第三个线程创建失败」，
  要求返回诊断、打开等待门、join 已启动线程，并在 5 秒内结束；另有正常路径与「工作线程能离开等待」两项。
  门是带 2 秒超时的 `condition_variable`，不是 `std::barrier`。
- `native/tests/progress_test.cpp`：并发写档的 `std::barrier(2)` 换成同样的超时门；若一方启动失败，
  另一方超时退出并把 `concurrent start timed out` 记入失败，而不是永久阻塞。
- `.github/workflows/macos-dmg.yml`：新增 `build/macos-tests`（`PVZ_ENABLE_DESKTOP=OFF`、
  `BUILD_TESTING=ON`、Universal 2、11.0）与「只编译测试目标」步骤（不跑 ctest、不启动应用）。
  **本机无法执行该工作流，MAC 编译门槛仍为未验证。**

## Task 4（A06）：辅助标签也必须过合同

- 根因：`inspectLevelSupport` 只在「需求表新增的标签」上查合同；由 `extra.night`/`extra.special`
  预先塞进 `support.modules` 的标签走了 `continue`，从不检查合同，于是 `night=true` + 只声明 `night`
  会得到 `mechanism=true`。
- 修复：需求循环只负责补模块；随后**对所有模块统一查合同**，缺失合同即视为未实现并写入 `unsupported`。
- 回归：`module_contracts_test` 新增「删掉 `night` 合同 + 声明 `night`」的构造，要求
  `mechanism=false` 且 `unsupported` 含 `night`。
- 审计：仍 `playable 1797 / mechanism 0`；`levels_by_worst_module` 现在把 `data_only` 与 `partial`
  分开（data_only 11、partial 2、unimplemented 1792、no_modules 4），不再把仅数据模块算作部分实现。

## Task 5（A03）：直射弹体的方向几何

- 根因：`updateShots` 的 Boss 命中条件是 `shot.x >= boss.x - 0.5 && shot.x <= next + 0.5`，
  只检查「Boss 在弹体左侧某处」，于是站在 Boss 右侧的射手开火时会打到身后的 Boss。
- 修复：改为按本 tick 的位移线段判定——`bossWithin(row, min(shot.x, next), max(shot.x, next))`，
  只在与 Boss 碰撞盒相交时命中。
- 回归：`targeting_test` 新增 `runBossBehind`（把 Boss 移到第 4 列、清空保留列，射手种在第 7 列，
  前面放一只僵尸触发开火，90 tick 后 Boss 血量必须不变），输出 `boss_behind=none`。
  修复前同一条件会命中（`7.5 >= 4.0` 且 `7.5 <= 8.12`）。

## Task 6（A05）：RTON 展开预算

- 根因：`rton.cpp` 的 `rawText()`/`recalled()` 只受「输入剩余字节」与数组/对象计数约束，
  一个 16,665 B 的文档能合法产出 2,113,536 B 字符串（126.8×），解码端没有任何倍数上限。
- 修复：`Reader` 增加 `expansionBudget_ = input * expansionFactor(8)`；字面串与表内召回都按
  「长度 + 1」计费，超预算即抛 `string expansion budget exceeded`。
- 回归：`native/tests/rton_budget_test.cpp`（CTest `rton_expansion_budget`）——807 B 的构造文档
  把 100 B 的表项召回 100 次，必须被拒绝且错误里点名展开预算；同形状的小文档（召回一次）必须正常解码
  并得到 `held`。修复前该文档会被完整解出，`require(refused)` 失败。

## 验证

- native **25/25**（新增 `thread_start`、`rton_expansion_budget`）、desktop **32/32**、`tools/obb` 46 项。
- `--audit-levels`：levels 1809 / playable 1797 / parsed 1809 / initializable 1797 / mechanism 0 / compared 0。
- `/U_WIN32` 单文件编译通过；macOS Actions 的编译门槛**尚未运行**。

## 剩余（本批未做）

Task 2（入口/需求/来源逐字段负例）、Task 3（波次按声明与作用域选择动作）、
Task 7（真实存档间歇失败根因）。Task 7 的旧记录与 600 次共享重试保留为「诊断改善」，未宣称根因闭合。

## Task 2（入口/需求/来源交叉绑定）：已完成

- 加载器新增四类拒绝：同一关卡两条入口记录；`archive_path` 不是 `.RTON`；
  关卡 `extra.package` 与入口 `package` 不一致；关卡 `extra.source`（`obb`/`obb-synth`）
  与入口 `release` 的合成标记不一致。另加 `document` 与需求表逐项比对（`LevelRequirement`
  新增 `document` 字段，`level_requirements.json` 已带该值）。
- `native/tests/entrypoint_trust_test.cpp`（CTest `entrypoint_trust`）：用单关夹具逐项注入
  重复记录、改包名、改文档号、非十六进制摘要、payload>slot、release 与关卡矛盾、
  非 RTON 路径、关卡自身改包、需求指向别的文档，全部必须抛错并点名关卡；缺入口表时
  允许降级加载，但 `entries` 必须为空且该关 `mechanism` 必须为假。
- 真实数据 1,809 条全部通过新校验；`--audit-levels` 仍为 parsed 1,809 / initializable 1,797。

## Task 3（波次解析回到声明与作用域）：已完成（证据侧）

- 重写 `tools/obb/wave_layouts.py`：manager 取自关卡 `Modules` 声明链（含跨包共享文档），
  扫到的候选只在唯一时使用并标 `planned_scanned`，多候选 `ambiguous_manager` 不选首项；
  动作经 `PackageGraph.resolve` 得到 `resolved/ambiguous/missing/unindexed_scope`；
  `Row`、`AdditionalPlantfood` 等保持出货 JSON 类型并附 `_kind`。
- 结果：`planned_scanned 1,712`、`planned 1`、`no_wave_manager 96`；动作 resolved 29,765 /
  ambiguous 40 / missing 12；未处理动作类 8,229；僵尸别名 781（已知 19）。
- 新增 8 个合成用例（同包同名、跨包共享、循环、双 manager、单一未声明候选、
  布尔/小数/字符串/空行）；`tools/obb` 46→54 项。差异解释见
  `docs/audits/2026-11-13-wave-resolution.md`。运行时不接入（`wave_manager` 仍 `data_only`）。

## Task 7（真实存档间歇失败）：诊断增强，根因仍开放

- 保留首次 AccessDenied 与 `0xC0000409` 记录（`docs/handoff/records/P02.1.md`）与现有
  600×5 ms 等待；明确区别：受控的共享冲突、只读属性两类已能稳定复现并被分类，
  生产环境的间歇失败仍无法在本机复现。
- 新增诊断：`save.cpp` 在耗尽共享重试后调用 Restart Manager
  （`RmStartSession`/`RmRegisterResources`/`RmGetList`）列出占用者，异常文本变为
  `cannot replace save (win32=…, kind=sharing, attempts=N, target=…, staged=…, holders=…)`；
  `shuttle_catalog` 在 Windows 上链接 `Rstrtmgr`。
- `save_failure_test` 要求受控共享失败的消息同时包含 `target=` 与 `holders=`，
  证明诊断路径被走到；不把等待时间延长当成修复。
- 结论：**根因未闭合**（未能复现生产失败，未拿到真实占用进程与调用栈），保持 open；
  下一步需要在实际失败机器上用 ProcDump/CDB 记录持有者与线程状态，再写 RED 用例。
