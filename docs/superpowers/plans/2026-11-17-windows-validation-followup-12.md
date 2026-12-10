# 第十二轮后Windows/data460.9实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用用户选择的当前会话直接实施，按Task1–8稳定编号跟踪。先读本轮报告，不重做已验证关闭的子项。

**本轮依据：** [第十二轮报告](../../audits/2026-11-17-windows-verification-12.md)，核心29/29、桌面38/38、OBB115/115、开发工具46/46、RTON6/6通过；旧报告只保留当时边界。

**Goal:** 完成可追溯、可验证的Windows10/11 x64完整C++复刻及正式安装/便携交付。

**Architecture:** 维持C++20/SDL3/CMake，运行时全部C++；Python/ADB/Craft/Ghidra仅作离线开发与参考采样。目录、ZIP及来源检查在任何构建/删除/重签前运行；实际同版原版样本决定复刻验收。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest、Python unittest、PowerShell7与Windows PowerShell5.1、Inno Setup。

**Spec:** 用户已明确选data460.9，先读[基线切换记录](../../audits/2026-11-16-data4609-baseline-switch.md)和[当前参考清单](../../evidence/active-reference.json)；[批准设计](../specs/2026-11-10-native-client-design.md)及用户后续Windows范围修订；[第十一轮缺口报告](../../audits/2026-11-16-windows-verification-11.md)、[81工作包执行图](2026-11-12-complete-replica-execution-map.md)和[完整剩余矩阵](../../handoff/windows-remaining-2026-11-16.md)。

## Global Constraints

- 当前Windows10/11 x64安装程序与便携ZIP；用户暂缓项保留ID，不进入当前退出条件。
- 不reset/clean、不清除或回滚玩家档、不整体stage原包/私人档/dump。保留首次失败和工作树；交付源/数据/资源与真实提交关联。
- 460.9切换后29/29、38/38、最终OBB115/115、dev46/46、RTON6/6通过；ZIP/Setup重编译、无参dummy一帧通过，未安装或真实互动。
- 用户已选APK460/data460.9/core460.10，当前环境ready=true，blob/生成物/编译锚同步；460.1只作历史。P01.1仍需隔离/更新控制和稳定采样，旧样本资格不自动继承。
- 9类联网都在范围；未调查不能标停服。当前mechanism0/compared0，开发curated关不等于原版完整首关。
- 新缺口用已归档负例RED→最小修复→适用GREEN；不因生成物与自身重建相等而自动更新信任锚。

## Review Focus

1. `-Zip native/src/battle.cpp`或链接目录下的输出必须在cmake/删除前拒绝（Task7）。
2. 同ID集合但ID-document被互换的真实输入必须失败（Task3）。
3. 直接路径与经Wrapper路径不得共用所谓完整激活链证明（Task3/4）。
4. full的缺失/不可读/格式错误输入须报告complete=false，partial不可升级构建锚（Task3）。
5. 同版原版整关、干净Windows安装/升级/卸载和真实存档故障要有独立证据（Task7/8及P01/P05）。

## 状态与执行次序

| Task | 本轮裁定 | 下一步 |
| --- | --- | --- |
| 1 | 线程协议本地回归通过 | 保留，不重写 |
| 2 | 当前运行时身份/范围和核字节门槛通过 | 保留，与Task3逐ID入口核验衔接 |
| 3 | full基本合同、逐ID比较、目录字段和激活路径子项已过 | 可信entry字节锚、当前内容版本、未知语义与异常报告 |
| 4 | 不存在显式scope不再stem兜底 | 保留回归，继续完整激活边与波次源链 |
| 5 | RTON本地门槛通过 | 保留；业务迁移仍属P10 |
| 6 | 接触顺序本地回归通过 | 保留；原版几何仍需采样 |
| 7 | 默认编码46/46及两shell的stage已测边界通过 | ZIP缺失parent/双向重叠、真实安装互动、干净系统与同提交签收 |
| 8 | 防御锁回归通过，实际故障根因未证实 | 真实句柄/栈/首次失败因果记录 |

顺序：**Task7剩余ZIP边界 → Task3可信入口摘要/当前内容版本和未知语义/错误合同 → Task4语义/波次；P01隔离及Windows真实安装环境可独立准备。** 所选切片闭合后做P04/P05第一份原版完整样板，再按机制族推广，不等待全部身份先完成首关。

### Task 1: 保留线程协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。
- [x] 本轮新目录全套验证通过，线程创建/worker异常与gate/join等旧修复保留。
- [ ] 仅相关接口变化后运行`ctest --test-dir <native-build> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`，无terminate/悬挂/丢进度；当前无重写任务。

### Task 2: 保留运行时来源身份和范围

**Files:** `native/src/catalog.{hpp,cpp}`、`entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`、`content_trust_test.cpp`。
- [x] 已读字节核验、inventory不可删、删plantfood拒绝、replay/capabilities的reviewed读取和fixture隔离保留，本轮相关回归通过。
- [ ] 来源接口修改后重跑`ctest --test-dir <native-build> -C Release -R 'entrypoint_trust|requirement_trust|content_trust|catalog|level_support' --output-on-failure`。离线逐ID漏洞属于Task3，不因此重写所有已过运行时路径。

### Task 3: 可信入口摘要、语义与内容版本

**Files:** `source_validation.py`、`test_source_validation.py`、`sun_droppers.py`、`test_sun_droppers.py`、`docs/evidence/active-reference.json`及生成/审核合同；必要时更新artifact/header，但不得自动信任当前树。

**Interfaces:** 保持verify现有参数和`errors/checked/mode/missing/complete`；增加独立可信的入口表预期摘要：kw-only `expected_entries_sha256: str | None = None`与CLI `--expected-entries-sha256`，full必须取得独立预期值，full不能从被测文件自身算出“预期”值。可信值来自已审阅构建/输入记录；partial只作诊断。

- [x] full基本参数/目录stream/path/slot/payload、原值严格类型及假declared已过；双文件ID互换现在被原入口表拒绝。
- [x] 源边保留owner document/source pointer/完整targets和通向答案的中间resolved边；direct与wrapped摘要已不同。本轮sun/ledger/manifest重生成一致。
- [ ] **1 可信入口RED：** 采用本轮full_swapped_ids_and_entries：OBB/blob不动，同时互换manifest、ledger、临时entries的beach_1/beach_10 ID，必须errors非空且complete=false；当前仍错误通过。保留原entries不动时14项拒绝回归。
- [ ] **2 可信入口GREEN：** 在解析/比较前核入口表字节与独立预期SHA，不依赖未核的inventory或两文件相等；补协调修改inventory、错摘要、缺预期值负例。全量原始正例继续通过，无法验证可信根不能更新构建锚。
- [ ] **3 内容版本RED→GREEN：** 选择时的active-reference.content与当前inventory/source_manifest不同；保留原迁移记录，明确`content_at_selection`选择时快照和`content_current`当前派生内容版本/验证报告/摘要。加入元数据自检，原始OBB/blob身份与派生版本分别核对；只有原包核验、生成一致和审阅通过才更新当前引用，不自动重签。
- [ ] **4 未知语义RED→GREEN：** 已知Dropper加Other@NoSuchNamespace仍resolved；无法用原始namespace/类型/可达性排除时保留未知/歧义。C++入口缺tag、自由状态与多声明聚合仍按封闭四态处理，不能默认absent或最后声明覆盖。路径修复不重写。
- [ ] **5 错误报告RED→GREEN：** 不存在OBB目前FileNotFoundError；覆盖不存在/不可读输入、坏JSON/归档/decoder，预期I/O和格式失败返回errors、complete=false且CLI JSON+非0，不吞编程错误。
- [ ] Run：来源/太阳单测、完整full CLI显式传所有输入和可信entry摘要、partial对照、实际1809正例及协调修改负例，再跑适用OBB/C++信任回归。新schema若有变更，独立核定位/字段后再审阅重签。

### Task 4: 保留精确scope，闭合波次和激活语义

**Files:** `package_graph.py`、`wave_layouts.py`、`test_package_graph.py`、`test_wave_layouts.py`及Task3共享源边合同。
- [x] 缺失显式路径unindexed_scope、真实路径/短namespace resolved；CurrentLevel和重复stem歧义旧回归通过。本轮sun及wave五项重生成一致，未改正式文件。
- [ ] 保留显式scope反例；仅修路径规范化的新证据，不恢复全局兜底。消费Task3完整owner/target边，不用manager+边数或类投影替代激活路径。
- [ ] 图/源schema变化后临时重生成表/账本并解释差异，做所选样板事件消费和原版比较。8229动作、781别名（旧引擎认识19）按P05/P07逐族落地；波次静态表仍data_only。
- [ ] Run：`python -m unittest discover -s tools/obb -p 'test_package_graph.py'`、`test_wave_layouts.py`及实际原包重生成；保持已过原值/数组pointer/作用域回归。

### Task 5: 保留RTON门槛

**Files:** `native/src/rton.*`、rton/rton_budget/Android格式测试。
- [x] UID、统一深度与key复制前预算等门槛未改，本轮适用测试通过；基础RTON6/6。
- [ ] 解析器变化才补第二解码器语料核对；C++2116/3私档为第五轮、Python2116全文为第六轮证据，本轮未重新导出私人档。P10业务语义与migration_verified=false不变。

### Task 6: 保留接触顺序

**Files:** `contact.hpp`、`battle.cpp`、targeting/attack_lifecycle/row_attack_bounds及回放测试。
- [x] 普通弹重叠目标等既有回归本轮通过；没有新增原版几何签收。
- [ ] 碰撞变化后重跑上述测试与完整Battle回放；内部半宽、PF共用接触算法不能代替P05/P09原版尺寸和时机证据。

### Task 7: ZIP所有前缀和双向重叠，再真实Windows验收

**Files:** `build_native_windows.ps1`、`test_zip_guard.py`、`test_stage_guard.py`、installer/native ISS和安装验证。

**Interfaces:** 保持Resolve-ZipPath/Resolve-StageDir与CheckZip/CheckStage纯验证入口；所有检查先于cmake、目录创建、删除、安装和压缩。

- [x] 新Resolve-ZipPath已前移，源码/仓库外/非.zip/已存在目录和普通stage/build子路径拒绝；LiteralPath压缩已接线；旧危险battle.cpp目标已拒绝。
- [ ] **1 RED：** 正式测试复用本轮两个shell探针：已存在junction下的缺失parent不能通过；Zip为StageDir/BuildDir祖先且名称.zip也必须拒绝。保留合法无链接新parent正例。只用纯函数或CheckZip和哨兵，不用真实危险删除复现。
- [ ] **2 GREEN：** 对完整候选路径无条件执行既存前缀的reparse检查，不能用parent已存在作为前提；stage/build与ZIP均检查相等和双向包含。规范化后只使用已验证绝对字面路径，所有检查都在副作用前。
- [ ] **3 验证：** 两版shell负例拒绝、哨兵/目录不变；开发工具全套与安全独立staging/ZIP/Setup/中文路径默认帧通过，不反复实现已过编码和stage门槛。
- [ ] **4 实际发行：** 干净Win10/11普通用户完成真实安装/首启/导入/互动/中文空格/高DPI/保存重启、升级修复/卸载保留档案及portable迁移。同提交源码/内容/资源/依赖许可/包摘要经P13验收后才正式交付；编译和一帧不替代此项。

### Task 8: 真实存档故障根因

**Files:** `save.cpp`、save_failure/progress测试、确需时`tools/dev/run_with_dump.py`。
- [x] 现有publish锁只算防御措施，本轮相关回归通过。
- [ ] 实际AccessDenied/0xC0000409时留目标/临时文件、占用句柄/权限、匹配PDB栈、线程及首次日志；当前recordBattleWin已串行replace，不能从加锁后通过推断“两rename”根因。无复现继续open，不阻断独立工作。
- [ ] 取得可达因果RED后做最小修复，验证并发导入/胜利、失败恢复、未知字段与原档保留；旧连续10轮通过自报不作本轮证据。

## 完整复刻的后续和前置材料

- [ ] **P01现在可推进：** 用户已选460.9组且输入切换通过。建立独立实例/副本和自动更新控制，核APK/OBB/core/data/save/input组合；不覆盖真实玩家档。按已批准同版目标冻结组别，再采输入/时钟/随机、事件与声画样本。
- [ ] 所选P03入口/演员/模块/资源切片闭合后做P04/P05第一份完整导航→选卡→战斗→结算→保存重启对照；不等2070边/1743身份全完才开始首个样板。
- [ ] 按P06–P13推广全部机制/角色/场地/模式/Boss；同时P10长期档案、P11的24流程、P12九类服务，最后全量组合/声画/性能验收。
- [ ] P14完成Windows同提交安装/便携、依赖许可、实际安装升级卸载及最终签收；P14.3暂缓，不进入当前Windows退出门槛。

现有ADB/Craft/Ghidra/ProcDump及ISCC可用，无需重装；所选组为data460.9。当前缺参考组的隔离与更新控制与独立原版样本、干净Win10/11验收环境、联网各服务的实际端点/账号条件与可用性证据、真实存档失败因果材料。完整范围继续按12类矩阵和81稳定ID执行，不把这8项前置任务当全部剩余工程。

460.9新增静态候选：共享RlConfig及3条活动定义；按P11.3/P12.7确认实际入口、玩法与领取资格，静态存在不等于服务或机制已实现。旧固定684提取器/旧split路径和旧460.1 pins不再用于活跃生成。

本计划近期小修收口后直接进入首个同版整关样板；P01/P04独立工作不因来源全库剩余问题停摆。其余已完成基础仅保留回归，完整未完范围仍按12类矩阵。
