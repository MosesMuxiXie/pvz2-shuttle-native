# data460.9基线下Windows后续实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用用户选择的当前会话直接实施，按Task1–8稳定编号跟踪。先读本轮报告，不重做已验证关闭的子项。

**Goal:** 完成可追溯、可验证的Windows10/11 x64完整C++复刻及正式安装/便携交付。

**Architecture:** 维持C++20/SDL3/CMake，运行时全部C++；Python/ADB/Craft/Ghidra仅作离线开发与参考采样。目录、ZIP及来源检查在任何构建/删除/重签前运行；实际同版原版样本决定复刻验收。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest、Python unittest、PowerShell7与Windows PowerShell5.1、Inno Setup。

**Spec:** 用户已明确选data460.9，先读[基线切换记录](../../audits/2026-11-16-data4609-baseline-switch.md)和[当前参考清单](../../evidence/active-reference.json)；[批准设计](../specs/2026-11-10-native-client-design.md)及用户后续Windows范围修订；[第十一轮缺口报告](../../audits/2026-11-16-windows-verification-11.md)、[81工作包执行图](2026-11-12-complete-replica-execution-map.md)和[完整剩余矩阵](../../handoff/windows-remaining-2026-11-16.md)。

## Global Constraints

- 当前Windows10/11 x64安装程序与便携ZIP；用户暂缓项保留ID，不进入当前退出条件。
- 不reset/clean、不清除或回滚玩家档、不整体stage原包/私人档/dump。保留首次失败和工作树；交付源/数据/资源与真实提交关联。
- 460.9切换后29/29、38/38、最终OBB110/110、dev34/34、RTON6/6通过；ZIP/Setup重编译、无参dummy一帧通过，未安装或真实互动。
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
| 3 | full/partial基本合同、目录stream/path/slot/payload、declared投影编辑拒绝已过 | 逐ID-document绑定、完整源边、未知语义与异常报告 |
| 4 | 不存在显式scope不再stem兜底 | 保留回归，继续完整激活边与波次源链 |
| 5 | RTON本地门槛通过 | 保留；业务迁移仍属P10 |
| 6 | 接触顺序本地回归通过 | 保留；原版几何仍需采样 |
| 7 | 默认编码34/34及两shell的stage已测边界通过 | ZIP输出预检、真实安装互动、干净系统与同提交签收 |
| 8 | 防御锁回归通过，实际故障根因未证实 | 真实句柄/栈/首次失败因果记录 |

顺序：**Task7 ZIP预检 → Task3逐ID定位/完整源边和错误合同 → Task4语义/波次；P01隔离及Windows真实安装环境可独立准备。** 所选切片闭合后做P04/P05第一份原版完整样板，再按机制族推广，不等待全部身份先完成首关。

### Task 1: 保留线程协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。
- [x] 本轮新目录全套验证通过，线程创建/worker异常与gate/join等旧修复保留。
- [ ] 仅相关接口变化后运行`ctest --test-dir <native-build> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`，无terminate/悬挂/丢进度；当前无重写任务。

### Task 2: 保留运行时来源身份和范围

**Files:** `native/src/catalog.{hpp,cpp}`、`entrypoint_trust_test.cpp`、`requirement_trust_test.cpp`、`content_trust_test.cpp`。
- [x] 已读字节核验、inventory不可删、删plantfood拒绝、replay/capabilities的reviewed读取和fixture隔离保留，本轮相关回归通过。
- [ ] 来源接口修改后重跑`ctest --test-dir <native-build> -C Release -R 'entrypoint_trust|requirement_trust|content_trust|catalog|level_support' --output-on-failure`。离线逐ID漏洞属于Task3，不因此重写所有已过运行时路径。

### Task 3: 逐ID绑定、完整源边与错误合同

**Files:** `tools/obb/source_validation.py`、`test_source_validation.py`、`sun_droppers.py`、`test_sun_droppers.py`、`package_graph.py`；证据schema、`artifacts.py`和`native/src/canonical_sources.hpp`仅在验证/审阅后随生成物更新。

**Interfaces:** 保留`verify(blob_path, manifest_path, ledger_path=None, decoder_path=None, entries_path=None, obb_path=None, mode="full") -> dict`的调用方式与`errors/checked/mode/missing/complete`字段。full输入必须有已审核的decoder/entries/OBB/ledger身份；partial只能诊断。将entries按ID索引后逐行比源locator，不能只取集合。完整边包含owner document、source pointer、reference、status、全部targets及中间resolved边，排序/重复/环处理明确定义。

- [x] full缺关键参数已拒，partial缺OBB complete=false；真实全量full正例1809条通过；假路径、slot/offset/payload与假declared投影负例已过，保留回归。
- [x] **1 逐ID RED：** 将本轮`source-probes.py`的full_swapped_ids转为正式测试：只互换beach_1/beach_10 manifest和ledger的id，OBB/blob/decoder/entrypoints保持原始，必须errors非空、complete=false；再测ID不变但重映射另一真实document及全部配套locator。当前应先确认RED：full误报complete=true。
- [x] **2 逐ID GREEN：** 对每个ID核entries中的document/archive_path/offset/slot/payload及摘要；entries字节自身必须绑定已审核输入pin，原始LevelDefinition/归档定位互证，禁止manifest提供起点后再自比。补同时伪造entries/manifest的负例；错源不能更新构建锚。
- [x] **3 完整边 RED→GREEN：** 本轮direct/wrapped完整图不同但activation相同；用相同alias且不同owner/source pointer、中间Wrapper、跨文件target与环做测试。完整规范化源边从原始PackageGraph提取，ledger逐边比且摘要重新计算；不是类名投影。新的完整路径摘要可以变化，需同步schema和生成物，先独立核原字段/定位再审阅重签。
- [ ] **4 未知语义 RED→GREEN：** 已知Dropper加Other@NoSuchNamespace仍resolved；没有类型/可达性排除证据就保留unknown。C++入口缺tag/自由状态/多声明须封闭四态与聚合，不以最后声明覆盖。
- [ ] **5 错误报告 RED→GREEN：** `full_missing_archive_path`当前抛FileNotFoundError；补不存在/不可读OBB、缺decoder/entries/ledger、无效JSON/坏归档测试。只捕获预期I/O/格式异常并返回errors、complete=false；CLI输出JSON且exit非0，不吞编程错误或显示成功。
- [ ] Run：`python -m unittest discover -s tools/obb -p 'test_source_validation.py'`及相关sun/graph/artifacts模块；完整CLI显式传`--blob --manifest --ledger --decoder --entries --obb --mode full`，当前正式全量正例通过，所有负例拒绝。再运行OBB全套及受影响C++信任回归。partial exit0不能成为生成物/发布门槛。

**完整源边执行记录（2026-11-17）**
- 边记录改为「owner document + source pointer + reference + status + alias/scope + 全部 targets（document/pointer/objclass，排序）」；`necessary()` 先收「碰到 dropper」与「走不通」的边，再按「目标对象内部含已收边」补上中间 wrapper 跳转，结论不再依赖条数或类名投影。
- 直接引用与经 wrapper 引用即使落在同一组数值上也得到不同 `activation_sha256`；`tools/obb/test_sun_droppers.py` 新增 `CompleteChains` 四例（direct/wrapped 不同链、同 alias 两个 owner 各自保留、跨文件 target 记自身文档、环可终止且两次 walk 一致），并保留原有的顺序无关性用例（改为比较语义字段，指针差异单列）。
- 重新生成 `sun_droppers.json`/`sun-dropper-sources.json`/`source_manifest.json` 后四态未变（898/546/226/139），说明证据结构变严格而判定未被本轮改写；`artifacts.json` 与 `canonical_sources.hpp` 同步重生成（1,832 文件 / 24 role）。
- 验证：`tools/obb` 115/115；native 29/29；desktop 38/38。

**逐 ID 定位执行记录（2026-11-17）**
- RED：`tools/obb/test_source_validation.py` 新增 `test_swapped_ids_are_refused`——把 `beach_1` 与 `beach_10` 的 `id` 在 manifest 与 ledger 里同时互换，OBB/blob/decoder/entrypoints 全部不动。旧 `verify` 只让表格与自己比，因此仍然 `errors=[]`、`complete=true`。
- GREEN：`tools/obb/source_validation.py` 在解码后装载 `entrypoints.json`，逐 ID 核对 `document/archive_path/offset/slot_length/slot_sha256/payload_length/payload_sha256` 七项，并检查两侧 id 集合相等、无重复；不一致报 "<id>: records a <field> the entry table does not"。交换 id 后 `complete=false` 且错误命中该消息。
- 验证：`tools/obb` 111/111（含 `test_source_validation` 17 例），真实 OBB 的 full 校验仍 `errors=[]`、`entrypoints 1809`、`slots/payloads 1809`、`droppers 900`。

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

### Task 7: ZIP输出预检与Windows真实验收

**Files:** `tools/build_native_windows.ps1`、`tools/dev/test_stage_guard.py`、`tools/build_installer.ps1`、native ISS和安装/路径测试。

**Interfaces:** 新增纯验证`Resolve-ZipPath([string]$wanted,[string]$repo,[string]$stage,[string]$build)`，空输出返回空串，有输出返回允许的绝对.zip文件路径；与`Resolve-StageDir`在任何cmake/删除/创建之前调用。`-CheckStage`保留兼容且先验证所有给定路径，只输出诊断，不构建/删除。

- [x] 缺省编码测试34/34；pwsh7.6.9和Windows PowerShell5.1目录探针均拒根/重叠/通配符/junction；LiteralPath删除已接线。本轮新stage/ZIP和无参dummy帧通过。
- [x] **1 ZIP RED：** 将本轮两shell的验证探针转测试，拒源码、仓库外目标、通配符、stage/build相等及双向重叠、任何reparse前缀、已存在目录和非.zip文件。允许独立`dist/`或`build/`子目录的.zip。只用CheckStage/纯函数；通过前后哨兵证明无cmake/删除副作用，不用真实危险文件删除复现。
- [x] **2 ZIP GREEN：** 在脚本起始规范化Stage/Build/Zip，ZIP必须限于明确允许输出区、与输入不重叠且无链接；修改点后只用已验证的绝对字面路径。删除/枚举继续LiteralPath；Compress-Archive的输入枚举也须验证特殊字符路径，不静默遗漏。真实独立安全staging/ZIP编译及中文路径默认帧回归通过。
- [ ] **3 实际验收：** 在干净Win10/11普通用户环境执行Setup，验证首启/资源导入/完整互动/中文空格/高DPI、保存重启、升级修复/卸载保留档案和portable迁移。460.9 Setup编译和ZIP smoke不替代此项。
- [ ] **4 同提交签收：** 源码/数据/资源/运行库/分发许可/包摘要关联真实提交；P13全范围通过后才正式交付。先精确审阅未跟踪文件，禁止整体提交原包或私人证据。
- [ ] Run：`python -m unittest discover -s tools/dev -p 'test_*.py'`在缺省编码下无skip通过；两shell负例全部拒绝、独立输出可用；实际ZIP/Setup及干净系统证据分别留档。

**ZIP 预检执行记录（2026-11-17）**
- `tools/build_native_windows.ps1` 新增纯函数 `Resolve-ZipPath($wanted,$repo,$stage,$build)`：空请求返回空串；否则拒绝通配符、仓库外、`dist`/`build` 根之外（源码目录因此被拒）、`dist`/`build` 根本身、与 stage 相等或位于 stage 内、位于 build 内、非 `.zip`、已存在目录、父路径经 reparse。脚本在 `Resolve-StageDir` 之后、任何 cmake/删除/创建之前调用它，并新增 `[switch]$CheckZip`（与 `-CheckStage` 一同只输出诊断后返回）。
- 归档段改为只使用已验证的 `$ZipPath`，父目录创建、删除与 `Compress-Archive -LiteralPath` 都走字面路径。
- 新增 `tools/dev/test_zip_guard.py` 12 例（两 shell 各跑）：源码树、仓库外、通配符、`dist` 根、非 `.zip`、stage 内、build 内、已存在目录全部拒绝；`dist/*.zip` 与 `build/artifacts/*.zip` 允许；`-CheckZip` 不创建任何文件或目录（副作用哨兵）；结构断言守卫先于 `cmake -S`、`Remove-Item -LiteralPath $StageDir` 与 `Compress-Archive`。红色先于绿色：先写测试确认 `-CheckZip` 未接线时失败，再接线。
- 验证：`tools/dev` 46/46（含原有 34 项）。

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
