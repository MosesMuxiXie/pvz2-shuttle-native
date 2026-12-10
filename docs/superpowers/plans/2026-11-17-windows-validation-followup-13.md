# 第十三轮后Windows/data460.9实施计划

> **For agentic workers:** Use superpowers:executing-plans，按用户已选的当前会话直接实施，保留Task1–8。第十三轮没有新增实现；旧细项与已过回归见第十二轮计划，以下为当前执行次序与退出条件。

**Goal:** 完成Windows10/11 x64原生C++高精度复刻，按同版原始证据逐项签收。

**Architecture:** C++20/SDL3/CMake不变，Python/ADB/Craft/Ghidra仅作离线开发工具；固定原始参考身份、核实际消费字节、用独立原版样本验收。原始基线与派生内容版本分别记录。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest、Python unittest、PowerShell7/5.1、Inno Setup。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、用户选择APK460/data460.9/core460.10与Windows范围；[第十三轮报告](../../audits/2026-11-17-windows-verification-13.md)、[第十二轮详细任务](2026-11-17-windows-validation-followup-12.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)、[完整剩余矩阵](../../handoff/windows-remaining-2026-11-16.md)。

## Global Constraints

- 当前Windows10/11 x64安装程序和便携ZIP；用户暂缓项保持稳定ID，不进入当前Windows退出条件。
- 不reset/clean、不整体stage原包/私人档/dump，不回滚/清除玩家档；准确记录当前未提交源码、输入和包摘要，不能只凭旧HEAD交付。
- 参考固定APK460/data460.9/core460.10；旧460.1留历史，旧录像/时序/地址和原版验收资格不继承。隔离/自动更新控制仍open。
- 本轮为定向复核：核心7/7、桌面4/4、工具46/46、RTON6/6；全量29/38/115沿用第十二轮，没有重编译/打包/安装。
- 新功能全部C++运行时；9类联网都在范围，未调查不算停服。mechanism0/compared0不能由初始化数或回归数提高。
- 所选样板只需对应入口/演员/模块/资源切片闭合，不能误设为2070引用边/1743身份全部完成才可启动首关样板。

## Review Focus

1. ZIP所有既存前缀及与stage/build的双向重叠在任何副作用前检查（Task7）。
2. 同时改入口/manifest/ledger也不能越过独立可信入口摘要（Task3）。
3. 选择时快照和当前派生内容摘要不可混用或自动重签（Task3）。
4. 未知模块类型及缺失/坏输入不能静默resolved或抛成无法审计的完整结果（Task3/4）。
5. 独立原版整关、真实安装和真实存档失败根因分别留证，不能由内部测试替代（Task7/8、P01/P05）。

## 批次和阶段退出条件

| 批次 | 执行内容 | 必须交付的证据 |
| --- | --- | --- |
| A1 / Task7 | 修ZIP剩余边界，保留已过源码/普通路径拒绝 | 两版shell的正式RED→GREEN、无副作用哨兵、安全独立ZIP实际通过 |
| A2 / Task3 | 独立入口摘要、当前内容版本、未知声明和错误合同 | 真实1809正例、协调改3文件拒绝、陈旧元数据拒绝、未知/格式失败明确报告 |
| B / P01+P04+P05 | 隔离参考组和声画资源可独立推进；闭合所选切片，做完整样板 | 同版导航→选卡→战斗→暂停/失败→结算→保存重启的独立原版对照，产生首份compared记录 |

**批次B进展（2026-11-17）**：P01隔离已完成——`ldconsole copy` 克隆实例1（`emulator-5556`，名称 `pvz-reference-4609`），原实例0退出，克隆身份 `ready=true`/OBB `93d92e78…`；三份参考证据见[批次A/B记录](../audits/2026-11-17-windows-followup-13-batch-a.md)。观察到的真实入口是 `你的房子 - 第 5 天`（阳光100、5张固定卡含冰莴苣、6割草机、墓碑地形），`投降`打开的是30钻石的`跳过关卡`；烘焙的 `frontyard_5` 记的是310阳光/4卡/12波，需按入口文档归因。首份compared仍待原生端支持关卡选择后产生。
| C / P06–P13 | 按机制/角色族、世界/模式/Boss推广，同时做P10档案/P11流程/P12服务 | 逐MOD/ACT/LVL/UI/NET源证据、字段/事件/表现差异、组合/长局/性能回放；未知保持开放 |
| D / P14 | Windows同提交安装与便携交付 | 干净Win10/11普通用户安装、互动、升级修复/卸载保留档案、迁移和依赖许可验收 |

### Task 1: 保留线程协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。
- [x] 第十二轮全量已验证，本轮130项输入无变化；没有重新运行全部线程测试或重写协议。
- [ ] 相关接口变更才重跑`ctest --test-dir <native> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`，无悬挂/terminate/丢进度。

### Task 2: 保留运行时核字节和范围

**Files:** `catalog.{hpp,cpp}`、content_trust/entrypoint_trust/requirement_trust及artifact/level_support测试。
- [x] 本轮核心定向7/7通过，保持inventory不可删、缺文件拒绝、fixture隔离及reviewed读取等门槛。
- [x] Task3影响来源接口/编译锚后重跑这组测试；固定二进制的信任锚与离线来源证明分别验收，不混淆已过门槛和未完入口摘要。（`ctest -R 'content_trust|entrypoint_trust|requirement_trust|level_support|artifacts|catalog$|level_entrypoints'` 7/7、43.31s；数据文件未改，`canonical_sources.hpp` 未重生成。）

### Task 3: 执行A2来源合同修复

**Files:** `tools/obb/source_validation.py`、`test_source_validation.py`、`sun_droppers.py`、`test_sun_droppers.py`、`artifacts.py`、`test_artifacts.py`、`docs/evidence/active-reference.json`及受影响生成物。

**Interfaces:** 保留verify现有参数/返回字段，增加kw-only `expected_entries_sha256: str | None = None`和CLI `--expected-entries-sha256`；full必须核入口表字节与独立已审阅摘要。不能从被测entries自行计算期望值；partial不能升级构建锚。

- [x] **1 RED：** 将本轮coordinated_ids临时副本转正式测试：原始OBB/blob不动，3文件同步交换真实两个ID，完整验证必须拒绝。复现：`build/audit/swap_proof.py` 用旧路径（期望摘要取自被测表）得 `complete=true`；正式用例 `test_a_coordinated_swap_is_refused` 现为GREEN。
- [x] **2 GREEN：** 在解析/逐ID比对前核可信入口SHA，覆盖错SHA/缺可信值/协调改inventory；全量原始1809正例继续通过。可信摘要取自已审核构建/输入记录，更新摘要必须有明确数据变更和独立核验。（`verify(expected_entries_sha256=...)` + `--expected-entries-sha256`；锚 `a6ead735…` 取自 `docs/evidence/active-reference.json`，不改表。）
- [x] **3 内容版本RED→GREEN：** 明确`content_at_selection`和`content_current`，后者记录真实inventory/source_manifest/entrypoints摘要及验证报告。当前选择时两项摘要与工作树不符；加入自检，保存历史迁移记录，不能自动覆盖或重签来消除差异。（`tools/obb/content_version.py --write` → `docs/evidence/content-current.json`，`--check` 报 drift=inventory+source_manifest、errors=0、warnings=2。）
- [x] **4 语义RED→GREEN：** 已知Dropper+Other@NoSuchNamespace仍resolved；未知类型没有排除证据就保留unknown/歧义。入口缺tag/自由状态/多声明按封闭四态聚合，不默认absent或最后声明覆盖。（`dropper_aliases()` 全局词表7别名；重生成产物与shipped字节一致 b2ad2bcb/3aefd572/6334e320，四态898/546/226/139不变。）
- [x] **5 错误RED→GREEN：** 以第十二轮缺OBB的FileNotFoundError为例，补不可读、坏JSON/归档/decoder；预期I/O/格式失败返回errors、complete=false，CLI JSON+非0，不吞编程错误。（`verify` 捕获 `OSError/ValueError` 并加“the archive is missing”；非dict入口表报“not a level table”；6条用例含CLI退出码。）
- [x] Run：来源/太阳/artifact相关单测→完整full正例与协调反例→适用OBB全套和C++信任回归。只在实际数据/schema变化且独立核对后更新inventory/header。（dev 49 OK/42.6s、obb 133 OK/194.6s、C++ 信任子集7/7/43.31s；inventory/header未改。）

### Task 4: 消费已通过的路径合同，继续波次/未知语义

**Files:** `package_graph.py`、`wave_layouts.py`、`test_package_graph.py`、`test_wave_layouts.py`和Task3共享源边。
- [x] 显式scope、owner/source/targets及Wrapper路径修复沿用第十二轮，不重新实现。
- [ ] 来源语义/schema变化后临时重生成并解释差异；用所选样板事件与原版验证真实波次消费，不能把静态data_only表当完成。
- [ ] 8229动作/781别名等按P05/P07逐族推进，保留原值/数组pointer/作用域回归。

### Task 5: 保留RTON门槛，业务迁移仍开放

**Files:** `native/src/rton.*`、rton/rton_budget/Android格式测试。
- [x] 本轮基础6/6；全量格式/预算及独立解码证据保留原轮次，源码和原始blob未变。
- [ ] 解析器或输入有变化才重跑适用独立语料；3私档格式通过不等于P10业务迁移，migration_verified=false保持。

### Task 6: 保留接触顺序，取证原版几何

**Files:** `contact.hpp`、`battle.cpp`及targeting/attack_lifecycle/row_attack_bounds/回放测试。
- [x] 第十二轮完整回归已有证据，本轮未重复全部战斗套件。
- [ ] 碰撞逻辑变化再回归；尺寸、攻击时机和目标规则在P05/P09按同版样本校准，内部半宽/PF共用算法不作原版证明。

### Task 7: 先执行A1路径修复，再做真实发行验收

**Files:** `tools/build_native_windows.ps1`、`tools/dev/test_zip_guard.py`、`test_stage_guard.py`、installer/native ISS。

**Interfaces:** 保持Resolve-ZipPath/Resolve-StageDir、CheckZip/CheckStage纯验证入口，全部检查先于cmake、创建、删除、安装、压缩。

- [x] **1 RED：** 将本轮两shell的missing_parent_below_junction、zip_ancestor_of_stage/build转正式测试；当前均被接受。哨兵/不存在目录保持不变，不能实删危险目标来测试。（三例先在两版shell各失败一次= `FAILED (failures=6)`，每例断言哨兵字节不变、目录未创建、ZIP未落盘。）
- [x] **2 GREEN：** 无条件对候选完整路径的所有既存前缀执行Assert-NoReparse，不以直接parent存在为前提；补相等和双向包含。仅使用验证后的绝对字面路径，保留合法无链接新parent正例。（`Assert-NoReparse $full` 无条件调用；新增 stage/build 反向包含拒绝“ancestor of the staging tree/build tree”；12项普通路径正例仍通过。）
- [x] **3 验证：** 默认编码开发工具全套、两shell负例/哨兵与独立安全ZIP通过；不重复重写已过编码和普通stage守卫。（`pwsh` 7.7.0 已装；`tools/dev` 49 OK，zip 守卫 25 OK，含 dist/build 子目录安全ZIP正例。）
- [ ] **4 正式验收：** 干净Win10/11普通用户完成Setup、首启/导入/互动、中文空格/高DPI、保存重启、升级修复/卸载保留档案及portable迁移；同提交源/数据/资源/运行库/许可/包摘要关联。现有包的一帧不替代此项。

### Task 8: 真实存档根因，不反复证明防御锁

**Files:** `save.cpp`、save_failure/progress测试、确需时`tools/dev/run_with_dump.py`。
- [x] 锁仅算防御措施，第十二轮回归保留，本轮没有新的故障因果记录。
- [ ] 真实AccessDenied/0xC0000409时保留目标/临时文件、句柄/权限、匹配PDB栈、线程和首次日志；有因果RED后最小修复并验证恢复/并发/未知字段和原档保留。无复现保持open，不阻断独立工作。

## 执行纪律和完整范围

默认下一批读本报告和当前差异后直接实施A1；若用户明确要求再次验证，按改动范围复核，输入未变时如实保留原状态，不把复核记成新实现。完成一批就记录变更、RED/GREEN、适用回归和剩余差异；缺陷没有修复证据不能关闭。

原版样板用隔离副本/参考测试档，不覆盖现有玩家档；先确认当前可进入关卡的真实入口身份，不把curated开发首关或显示标题当标准答案。460.9的RlConfig和3个活动定义仍需核真实入口/玩法/服务资格。

完整工程仍包含115类机制、全部角色/模式/Boss和声画资源、长期档案/迁移、24产品流程、9类联网、全量组合/性能与Windows发行。稳定81工作包和12类矩阵保持；准备干净Windows测试环境、独立声画/玩法样本与服务测试条件，已有ADB/Craft/Ghidra/ISCC无需重装。
