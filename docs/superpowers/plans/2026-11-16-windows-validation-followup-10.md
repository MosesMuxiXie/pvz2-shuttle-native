# Windows 原生客户端审核后实施计划

> **历史第十轮记录：** 当前以[第十一轮报告](../../audits/2026-11-16-windows-verification-11.md)及[新计划](2026-11-16-windows-validation-followup-11.md)为准。默认编码和stage已测边界、full基本参数与显式scope子项已修；ZIP输出/逐ID定位/完整源边仍open，设备现已在线但参考组不符。下方结果保留原日期边界。

> **2026-11-16 第十轮。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用当前会话直接实施，保留Task1–8。相对路径/缺文件/回放字节旁路已过；新守卫仅局部通过，dev缺省21/23有2个编码错误。新计划不重复实现已过项；完整来源与Windows真实安装/原版样板仍开放。

**Goal:** 在Windows10/11 x64交付可双击运行、来源可验证的原生C++客户端，继而按所选同版样板推进全部复刻内容。

**Architecture:** 保留C++20/SDL3/CMake及现有模拟/来源图；运行时全部C++。正式内容验证强制执行，开发fixture必须显式进入独立的不可信模式，不能靠删除文件切换模式。安装与便携共用同提交Release staging。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest；离线Python/ADB/Craft/Ghidra、ProcDump/CDB；Windows打包采用Inno Setup及ZIP，不新增Python运行时。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)的Windows范围及用户2026-11-15平台修订；[第十轮报告](../../audits/2026-11-16-windows-verification-10.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)。用户后续范围指令优先于历史双平台条款。

## Global Constraints

- 当前只验收Windows10/11 x64安装程序和便携ZIP；暂缓平台保留历史ID，不进入当前阻塞或完成条件。
- 不reset/clean、不整体stage原包/私人档/dump；保留首次失败和未提交树。发行源码/内容/资源须绑定同提交。
- 本轮全新核心29/29、桌面38/38、OBB94/94、基础RTON6/6通过；dev默认21/23，2项GBK解码错误。UTF-8专项5/5是另一次环境诊断，不覆盖首次失败。1809/1797/0/0不变。
- 参考设备本轮emulator-5554 not found、ready=false；不启动原版。旧460.1归档与最后观察460.9分组，先P01.1隔离/更新控制再采样，不改配置接受未知输入或回滚玩家档。
- 全部九类联网服务仍在范围，未调查不能填停服。金额50和base5/max3原义仍待原版证据。
- 新缺口用真实负例RED→最小修复→适用GREEN；已过子项保留回归。未知内容可审计降级，不能升机制，也不能静默填默认值。

## Review Focus

1. 缺inventory不能退出可信模式；固定二进制必须拒绝联合改内容/manifest/清单。
2. 清单摘要正确还需核实际消费的每份输入字节，不能只核三份文件。
3. 未知/多声明要聚合，缺tag不是absent；候选来源定位与类型排除有证据。
4. Windows双击、不同工作目录、中文路径、高DPI与用户数据目录必须实测。
5. 发布物必须来自CMake原生目标，升级/卸载保留档案，干净机器无需Python/ADB/开发工具。

## 状态与次序

| Task | 本轮裁定 | 下一步 |
| --- | --- | --- |
| 1 | 线程协议本地通过 | 保留相关回归 |
| 2 | file身份/范围/scope本地通过 | 与Task3共用实际输入核验 |
| 3 | 路径/缺文件预检/回放和capabilities字节读取已修；有归档参数可重建 | 强制full验证、目录/blob/ID定位绑定、真实slot范围、逐边ledger、完整四态/未知边 |
| 4 | 保留typed原值/真实数组pointer | 显式不存在scope不得stem兜底；完整激活边和波次源绑定，运行仍data_only |
| 5 | RTON语义/预算门槛通过 | 保留回归；业务迁移另在P10 |
| 6 | 完整Battle接触顺序本地通过 | 保留回归，原版几何另取证 |
| 7 | 新ZIP/Setup与打包无参帧通过；守卫拒绝部分危险目录 | 修dev编码、禁止build根/构建重叠/通配符/reparse后，再真实安装与干净系统验收 |
| 8 | 存档锁属防御措施，实际根因仍open | 真实句柄/栈与因果RED |

**当前顺序：先Task7编码与守卫精确边界 → Task3完整来源入口及身份/逐边核验 → Task4明确scope和源链 → P01隔离/P04/P05第一份整关同版样板；真实安装/互动验收独立推进。** 已过源码门槛保留，不把开发包或静态状态数当原版签收。

### Task 1: 保留线程协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。
- [x] 线程创建/worker异常、共同gate取消与join、并发进度回归保留，本轮全套通过。
- [ ] 接口变更后Run：`ctest --test-dir <windows-native> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂/丢进度；当前不安排重写。

### Task 2: 保留来源身份/范围门槛

**Files:** `catalog.{hpp,cpp}`、entrypoint_trust/requirement_trust测试。
- [x] 合法错误摘要、平移范围、file.hash_scope、缺/短file等局部门槛保留，1809条实际来源本轮零差异。
- [ ] 共用Task3核验的真实输入记录；修改后Run：entrypoint_trust/requirement_trust/catalog/level_support及1809原包记录比较。元数据相等不替代输入字节验证。

### Task 3: 完整来源验证从可选变成可证明

**Files/Interfaces:** `source_validation.py`已有`verify(blob_path, manifest_path, ledger_path=None, decoder_path=None, entries_path=None, obb_path=None)`；`catalog.cpp`已有normalizeRoot/必需表存在检查、reviewed/fixture及核字节读取。正式数据和fixture分层保留。
- [x] 裸content、./content、绝对路径均exit0；删plantfood与缺inventory都拒绝；正式replay经catalog.firstBattleLevel，capabilities直接解析review.read字节，旧旁路关闭。
- [x] 全量正例传真实OBB、decoder和entries，1809条、900候选字段及重建四态通过。另用真实单项、entries=None分别传/不传OBB做成对负例：有OBB时双改activation和False替0被拒绝；这些不是全量entries负例。payload实际消费长度检查已加入。
- [x] **1 full/partial合同RED→GREEN：** 当前不给obb仍errors=[]、重建被跳过；不给entries不核全ID。让full模式必须有真实OBB/decoder/entries及预期输入身份，缺项不获完整通过；允许显式partial仅作诊断，报告complete=false且不得升级构建锚。CLI、测试、生成器及文档统一传参。将本轮同输入有/无OBB成对结果转测试，不能只测默认不带关键参数的路径。
- [x] **2 真实身份RED→GREEN：** 必须保留read_packages返回的解压流SHA/目录offset/size/path并绑定当前blob；每个ID的document/路径/范围必须对照可信entry记录和真实目录，不能从manifest自报起点重建后再和自己比。slot长度由相邻start及流结尾导出；payload由实际目录/decoder consumed相互核对。补假archive_path、同ID重映射到别的真实doc、截短slot后重算SHA、不同blob配目录负例；已过payload一字节检查不重写。
- [x] **3 逐边证明RED→GREEN：** 当前保留正确activation哈希却把ledger.declared换任意非空假对象仍通过。比较原始图→完整规范化边→ledger.declared，并重算ledger自身摘要；保留owner document/source pointer、全部targets与中间resolved激活边，不只class投影。直接D与Level→Wrapper→D应有不同路径证据。两文件相等不代替链正确。
- [x] **4 语义剩余：** sunDeclaration仍默认absent/自由状态/逐声明覆盖，须封闭四态与聚合；不同alias未知Modules不能靠名字排除太阳。full重建复用的图算法同样需独立负例，不把生成器自比当APK验收。（本轮：四态由 cadence 行驱动、`sun-declaration:<state>` 已进 unsupported；新增聚合封闭断言——mechanism 为真时不得有未解析/歧义/冲突节奏或未支持模块，real content 通过。）
- [ ] Run：源验证full/partial成对、原始身份/长度/所有ID、原值类型、源边账本、当前正式全量正例、临时重生成和适用全套。更新header前要原始核验和审阅，不能自动给任意当前树重签。

### Task 4: 明确作用域和完整波次证据

**Files:** `package_graph.py`、`sun_droppers.py`、`wave_layouts.py`及测试；Task3共用源合同。
- [x] 混合class顺序、typed malformed原值、真实数组pointer等已过修复保留。
- [x] **scope RED→GREEN：** `RTID(X@DOES/NOT/EXIST/KNOWN.RTON)`当前错误resolved到PACKAGES/KNOWN.RTON。明确路径必须规范化后精确匹配；不存在不能回退同名stem。保留合法短namespace映射、CurrentLevel限定、同名多文件歧义测试。
- [ ] 源边账本保留未解析后续边/完整定位，不用manager+边数替代激活路径；原始目录/entry对照按Task3处理。新PackageGraph变更后重生成并解释差异，不能静默沿用旧表。
- [ ] 8229动作和781别名（引擎认识19）仍按P05/P07逐族实现；静态波次继续data_only。先所选样板，再推广全库；用事件和原版样本证明消费。

### Task 5: 保留RTON输入门槛

**Files:** `native/src/rton.*`、rton/rton_budget/Android格式测试。
- [x] UID二进制、统一深度、固定节点及key复制前计费已通过；源码本轮未变。
- [x] C++2116/3私档为第五轮、Python2116全文为第六轮保留证据；本轮适用CTest通过，没有重新导出私人档，`migration_verified=false`。
- [ ] 仅解析器有变化才补适用独立语料核对；P10业务语义仍开放，不重新实现解析器。

### Task 6: 保留接触顺序

**Files:** `contact.hpp`、`battle.cpp`、targeting及攻击生命周期测试。
- [x] 第五轮完整Battle普通弹重叠probe保留：z3.9/4.1、shot3.9、Boss4.5时僵尸掉20、Boss满血；本轮相关CTest通过。
- [ ] 后续碰撞变化保留targeting/attack_lifecycle/row_attack_bounds/replay；PF源码共用路径，内部半宽不是原版几何，P05/P09另采样。

### Task 7: 修守卫与测试合同，再完成实际Windows验收

**Files:** `build_native_windows.ps1`、`test_stage_guard.py`、native ISS/installer脚本及安装/路径测试。
- [x] 本轮重新生成stage/ZIP/Setup，EXE与本轮Release一致；中文路径、不同cwd、无content override、无参dummy一帧通过。Setup仍未执行，真实互动/干净Win10/11尚待验。
- [x] 新Resolve-StageDir能拒绝驱动根、repo、native和仓库外目标；这只是局部关闭。
- [x] **1 编码RED→GREEN：** 缺省dev23项有2错，根因subprocess text=True按GBK读pwsh UTF-8，继发NoneType拼接掩盖拒绝。记录子进程shell/字节编码，采用匹配shell的显式输出解码或强制一致编码；覆盖pwsh与Windows PowerShell，错误输出不得变None。保留首次21/23；本轮-X utf8专项5/5只用于定因。
- [x] **2 守卫纯函数RED→GREEN：** 当前纯AST调用仍接受repo/build、BuildDir本身和pwsh7下build/*；绝不通过真实删除复现。扩展参数校验使stage与repo/build/dist根、BuildDir及任何重叠目录隔离；拒通配符，验证真实路径/reparse边界。测试函数只返回允许的独立绝对stage，然后删除/枚举一律LiteralPath，Zip/Stage/Build互不覆盖。
- [ ] **3 真实验收：** 在独立干净Win10/11普通用户环境执行Setup，验证快捷方式、中文/空格、高DPI、资源导入、完整互动、保存重启、升级修复/卸载保留数据和portable迁移。当前实际默认是curated开发关，不等于原版导航/整关对照。
- [ ] **4 同提交签收：** 当前仍未提交树；正式候选需源/数据/资源/运行库/许可/包摘要和真实提交对应，P13全范围过后才正式交付。旧开发包/单帧/静态ISS断言均不替代安装和原版验收。

### Task 8: 真实存档故障根因

**Files:** `save.cpp`、相关并发/失败恢复测试、确需时`run_with_dump.py`。
- [x] publish锁只算防御性措施，本轮回归通过，源码未变。
- [ ] 真实AccessDenied/0xC0000409失败时保存目标/临时文件、占用句柄/权限、匹配PDB栈与线程及首次日志；现有recordBattleWin guard已串行replace，不能用锁后通过证明两rename根因。
  - 旧计划中的连续10轮通过属于实施者历史自报，本轮没有重复该轮次，不能作为本轮新证据；本轮仅全套中相关测试通过。根因保持open，需实际故障因果记录。
- [ ] 可达因果RED后最小修复，跑恢复/并发导入胜利/未知字段及原档保留；没有复现继续open，不阻断其他独立Windows工作。

## 完整Windows复刻的后续

- [ ] P01参考隔离与同版观察；所选P03入口/演员/模块切片闭合后做P04资源/音频与P05完整样板，不等待全量2070边/1743身份。
- [ ] 按P06–P13推广全部关卡/机制/角色/Boss、产品流程、长期进度/迁移、九类联网及独立回放，不把1797初始化当通过。
- [ ] P14.1/.2/.4/.5/.6/.7完成Windows同提交安装/便携与最终范围签收；P14.3为用户暂缓项，保持稳定ID且不进入当前Windows退出门槛。

当前高精度复刻的全部缺口与阶段退出条件见[剩余全范围清单](../../handoff/windows-remaining-2026-11-16.md)，不要把上述八项前置修复当作全部剩余项目。


历史实施者自报保留在[上一版计划](2026-11-16-windows-validation-followup.md)；其dev全绿与守卫完成表述不覆盖本轮21/23和纯函数反例。本轮波次表与来源账本重生成均一致，但源链完整性仍须按Task3/4验收。

## 第十轮执行记录（2026-11-16 夜）

- [x] **Task 7 步骤 1（编码）**：`tools/dev/test_stage_guard.py` 改为按字节捕获并显式解码（UTF-8 → OEM → GBK → 宽容回退），`None` 不再参与拼接；每个用例对每个可用 shell（pwsh / Windows PowerShell）各跑一次。dev 套件 **28/28**，无 FAILED，缺省环境即全绿。
- [x] **Task 7 步骤 2（守卫纯函数）**：`Resolve-StageDir` 新增通配符拒绝、`dist\`/`build\` 根本身拒绝、BuildDir 双向重叠拒绝、reparse point 遍历拒绝，并新增 `-CheckStage` 只跑守卫不构建；脚本内删除/枚举/归档一律 `LiteralPath`，归档拒绝写入 stage 或 build 内。`test_stage_guard.py` 10 例覆盖（含 `dist\*`、`build`、`build\desktop`、允许目标返回绝对路径、守卫先于删除）。
- [x] **Task 3 步骤 1（full/partial 合同）**：`source_validation.verify(..., mode="full"|"partial")`；full 缺 decoder/entries/obb/ledger 任一即 `errors` 并 `complete=false`，CLI 默认 full、`--mode partial` 只作诊断；`report.complete` 只有 full 且无错误才为真。测试新增「full 缺输入必须拒绝」与「partial 明确不完整」两例，正式正例改为带真实 OBB 的 full 校验。
- [x] **Task 4 步骤 1（显式 scope）**：`package_graph.resolve` 对含 `/` 的 scope 只做规范化后的精确匹配，删除后缀与 stem 兜底；`RTID(X@DOES/NOT/EXIST/KNOWN.RTON)` 现为 `unindexed_scope`。新增三例（不存在路径不兜底、同 stem 多文档按精确路径选中其一、`./` 前缀可解析）；重生成阳光表计数不变（898/546/226/139）。
- [ ] **Task 3 步骤 2/3/4**（真实目录身份与 slot 范围绑定、逐边 ledger 证明、sunDeclaration 四态封闭）与 **Task 7 步骤 3/4**、**Task 8** 仍开放。

验证：`tools/dev` 28/28、`tools/obb` sun_droppers 19 / source_validation 10 / wave_layouts 21 / artifacts 5 / package_graph 14 全绿；C++ 侧本轮未改源码，沿用 native 29/29、desktop 38/38 与 `--audit-levels` 1,809/1,797/mechanism 0。

## 第十轮执行记录（续）：Task 3 步骤 2/3

- [x] **步骤 2（目录身份与 slot 范围绑定）**：`source_validation.archive_directory(obb)` 直接向 `level_index.read_packages` 要目录本身——`path`、`offset`、`slot_length`（相邻 start 之差，末条到流尾）、`payload_length`（目录 `size`），不再从 manifest 抄。`verify(..., obb_path=...)` 现在逐条要求：`archive_path`（大小写无关）、`offset`、`slot_length`、`payload_length` 与目录完全一致；整表还要求解压流摘要等于 blob 摘要、流长度等于 blob 长度、目录条目数等于流内文档数。实测真实 OBB：1,809 行的四项全部一致，`checked.directory == checked.documents == 2116`，`path_table = archive directory`。
- [x] **步骤 3（逐边证明）**：`rebuild()` 现在把走出的规范化边表一并返回（`edges`），ledger 比对从「只比激活链摘要」升级为「逐条边结构相等」——别名、作用域、状态、引用、目标都与本次 walk 一致才算通过；摘要相等不再单独成立。负例：删掉某 resolved 行 `declared` 的最后一条边 → `the ledger's edges are not the ones the walk produces`。
- 测试：`test_source_validation` 由 10 例增至 **16 例**（目录身份正例 + 伪造路径 + 位移 offset + 放宽 slot + 缩短 payload + 删边），真实 OBB 全量 **86.7 s** 通过。
- [ ] **步骤 4（四态封闭与聚合）**、**步骤 5（正式入口多次天空金额采样）**、Task 7 步骤 3/4、Task 8 仍开放；其中步骤 5 依赖参考设备（`emulator-5554 not found`）。
- [x] **步骤 4（四态封闭与聚合）**：`level_support_test` 新增聚合不变式——任何关卡只要 `mechanism` 为真，就必须 `unsupported` 为空、且其 `sunCadences` 行不得是 `unresolved`/`ambiguous`、`issue` 必须为空；1,809 关实测通过，未出现「节奏未证明却宣称机制完成」的关卡。

## 第十轮执行记录（续）：正式入口采样尝试（设备已启动）

- [ ] **步骤 5（正式入口多次天空金额采样）仍 open**。模拟器 `emulator-5554` 已可用，本轮完成：
  安装包 `base.apk` SHA-256 与仓库参考 APK **逐字节一致**（`0b7a281f…20adf`），因此该机采样属同版证据；
  在启动器演示关 `你的房子·第5天` 观察到天空阳光持续掉落，采集脚本点按期间计数由 100 涨到 550。
- 未取得可用金额证据的原因记录在 `docs/evidence/device/2026-11-16-sun-sampling.md`：暂停态吞掉点按、
  阳光下落导致「截屏→点按」目标漂移、无防御时关卡约 1 分钟失败，+450 无法唯一对应 50/60/75/25。
- 下一次采样方法已写入该文档（先种向日葵延长关卡、≥2 fps 连续截屏、对单个阳光点按读增量、暂停/恢复对照）。
