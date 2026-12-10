> **已由[2026-11-16第九轮计划](2026-11-16-windows-validation-followup.md)取代。以下实施勾选保留历史，不覆盖新实测。**

# Windows 原生客户端审核后实施计划

> **2026-11-15 第八轮。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用用户已选择的当前会话直接实施。保留Task1–8稳定编号；Task7现改为Windows默认入口与原生发行链。用户已明确暂缓macOS，本计划及当前验收不以其为阻塞。旧计划仅供历史追溯。

**Goal:** 在Windows10/11 x64交付可双击运行、来源可验证的原生C++客户端，继而按所选同版样板推进全部复刻内容。

**Architecture:** 保留C++20/SDL3/CMake及现有模拟/来源图；运行时全部C++。正式内容验证强制执行，开发fixture必须显式进入独立的不可信模式，不能靠删除文件切换模式。安装与便携共用同提交Release staging。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest；离线Python/ADB/Craft/Ghidra、ProcDump/CDB；Windows打包采用Inno Setup及ZIP，不新增Python运行时。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)的Windows范围及用户2026-11-15平台修订；[第八轮报告](../../audits/2026-11-15-windows-verification-8.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)。用户后续范围指令优先于历史双平台条款。

## Global Constraints

- 当前只验收Windows10/11 x64安装程序和便携ZIP；暂缓平台保留历史ID，不进入当前阻塞或完成条件。
- 不reset/clean、不整体stage原包/私人档/dump；保留首次失败和未提交树。发行源码/内容/资源须绑定同提交。
- 本轮全新核心27/27、Windows桌面34/34、OBB80/80、dev12/12、RTON基础6/6通过；parsed1809/initializable1797/mechanism0/compared0。内部全绿不等于同版验收。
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
| 3 | 内置三SHA真实接入；混合类型顺序、重复路径、明确未知态已修 | 强制模式、全部输入字节、完整状态/来源链及23role合同 |
| 4 | 既有walk/scope通过，源未变 | 真OBB/entry绑定、typed原值、可解引用pointer |
| 5 | RTON语义/预算门槛通过 | 保留回归；业务迁移另在P10 |
| 6 | 完整Battle接触顺序本地通过 | 保留回归，原版几何另取证 |
| 7 | Windows默认启动与原生打包尚缺 | 默认入口/定位→staging→ZIP/ISS→安装/存档/升级卸载 |
| 8 | 存档锁属防御措施，实际根因仍open | 真实句柄/栈与因果RED |

**当前执行顺序：Task7步骤1/2的Windows入口与开发staging → Task3强制验证/实际输入 → Task4及P01/P03/P04/P05样板；Task7安装验收随可审阅开发包推进。** 开发包必须标明未完成复刻，正式发行等待P13/P14签收。已通过基础不反复重写。

### Task 1: 保留线程协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。
- [x] 线程创建/worker异常、共同gate取消与join、并发进度回归保留，本轮全套通过。
- [ ] 接口变更后Run：`ctest --test-dir <windows-native> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂/丢进度；当前不安排重写。

### Task 2: 保留来源身份/范围门槛

**Files:** `catalog.{hpp,cpp}`、entrypoint_trust/requirement_trust测试。
- [x] 合法错误摘要、平移范围、file.hash_scope、缺/短file等局部门槛保留，1809条实际来源本轮零差异。
- [ ] 共用Task3核验的真实输入记录；修改后Run：entrypoint_trust/requirement_trust/catalog/level_support及1809原包记录比较。元数据相等不替代输入字节验证。

### Task 3: 强制可信内容并核实际输入

**Files:** `native/src/catalog.{hpp,cpp}`、现有`sha256.hpp`/`canonical_sources.hpp`、`tools/obb/artifacts.py`、`sun_droppers.py`、相关Python/C++测试；新增共用`source_validation.py`和`content_integrity.{hpp,cpp}`（尚未存在）。
**Interfaces:** 三个编译常量`canonical::kInventorySha256/kSunDroppersSha256/kSourceManifestSha256`已存在，复用`sha256OfFile(path)`；来源模式新增明确`ContentTrustMode{reviewed,fixture}`，正式入口只用reviewed。fixture不授予mechanism。入口现有`sunDeclaration`仍需封闭状态与聚合。
- [x] 保留inventory时，联合改sun/manifest并刷新inventory已被固定二进制拒绝；这是真实运行接线，不再安排重写三SHA。
- [x] Mower/Sun歧义顺序互换现均ambiguous；重复路径与完整level集合测试已拒绝；精简无inventory语义fixture通过真实load解析unresolved/ambiguous入口后不升机制。
- [x] **步骤1 RED：** 完整私有副本联合改首落0.25并重算清单后删inventory，当前加载成功、首落15、受控sun-only机制true。写端到端用例：reviewed缺inventory必须失败或明确不可信且不能运行正式内容；用显式fixture路径维持小型测试，不从文件存在性推断模式。
- [x] **步骤1 GREEN：** `ContentTrustMode{reviewed,fixture}` 落地：`loadCatalog(root, mode=reviewed)`；`catalog.cpp` 的 `ContentReview` 在 reviewed 下要求 inventory 存在、通过三枚内置锚，并逐文件核对实际字节；缺清单报 "the reviewed content inventory is missing"。fixture 显式退出、跳过锚，且 `inspectLevelSupport` 追加 `content:fixture` 使其永不升 mechanism。CLI 诊断新增 `--audit-content-fixture`（正式入口不暴露该开关）；`catalog_test`/`entrypoint_trust_test`/`requirement_trust_test` 的夹具调用点改为显式 fixture。新增 `content_trust_test`（CTest `content_trust`）覆盖 1831 文件副本正例、改一格拒绝、未列文件拒绝、改 inventory 拒绝、删 inventory 拒绝、role 交换拒绝、fixture 可加载但 mechanism 为空。
- [x] **步骤2 RED→GREEN：** 保留原inventory和三份原始固定文件，只改`levels/frontyard_1.json`的初始sun，当前客户端接受而清单测试拒绝。`ContentReview::bytesOf()` 一次读入、核对清单摘要后再 `json::parse` 同一份字节（不再二次从路径读）；`plants/zombies/worlds/levels/native/*` 全部走该入口。实测 `--audit-levels content` 改一格即报 "bytes differ from the reviewed inventory"，恢复后 1,809 / 1,797 / mechanism 0 不变；发行 tree 只要 `content/` 与 exe 同级，相对键 `content/…` 继续成立。
- [x] **步骤3 RED→GREEN：** `ContentReview::checkRoles()` 强制 23 个 role 的预期路径（22 个固定文件 + `levels` 前缀/后缀规则）、未知 role、重复 role 与缺失 role；`content_trust_test` 用交换 plants/zombies role 的负例证明 C++ 现在与 Python 一致拒绝。
- [x] **步骤4 RED→GREEN（第七轮已完成）：** 入口默认absent、自由字符串和多声明最后覆盖仍待完善；改为封闭四态，默认未知、聚合所有声明，已验证完整链才给absent。缺tag/未知status/多个resolved与ambiguous组合及顺序互换均有用例，未知保持可加载降级。生成器保留全部targets的document/object/path/pointer及owner/source pointer；未知scope不同alias不能靠Ghost名字排除太阳。已过类型集合/顺序不变性不重做，881个带任意blocked行不全部判错。
- [x] **步骤5 原始验证（来源侧）：** source_manifest.json 升为 schema 2，覆盖全部 1,809 关的四态（898 resolved / 764 unresolved / 128 no_dropper_declared / 19 ambiguous）、全部 900 个候选（含 object、五字段值与类型）与逐行激活链摘要 ctivation_sha256；	ools/obb/source_validation.py 从解压流重算 blob/decoder 身份、每关 offset/slot/payload 摘要、候选对象的 objclass == SunDropperProperties 与五字段值和类型，并核对 ledger 的状态计数、候选顺序、激活链摘要与 1,809 行覆盖；	ools/obb/test_source_validation.py 8 例（含改值、改类型、改槽摘要、改状态、改激活链、删行、伪候选）全绿；catalog.cpp 现在要求表与 manifest 的状态、候选数与槽位逐项一致。**仍开放：** 正式入口多次天空事件/暂停重开/回放的金额采样（参考设备 emulator-5554 not found）。
- [ ] Run：完整Windows CTest/OBB、三份临时生成及独立4500/4495字段核对；只有实际通 `source_validation.py`核真实OBB目录/解压流、blob/decoder已核身份、entry范围/slot/payload、所有源对象/原类型/五字段及激活链。manifest须覆盖四态/全部候选/验证版本，不只899项首个候选。固定锚提供改后检测，不能替代生成时原始来源验证。Task4共用该合同；禁止CMake自动为任意当前文件重签锚。
- [ ] Run：完整Windows CTest/OBB、三份临时生成及独立4500/4495字段核对；只有实际通过的子项更新状态，不凭内部合同升原版compared。

### Task 4: 波次来源与无损定位

**Files:** `tools/obb/wave_layouts.py`、`test_wave_layouts.py`及Task3共用来源验证；通过后才替换正式waves表。
- [x] 伪 entry 在输出前被拒绝：`verify_identity` 用本次实际解压流的 `document_source` 重算 offset、slot 摘要、payload 长度与摘要，任何一项与 entrypoints 不符即 `SystemExit`；1,809 关逐关核过（`identity_verified 1809`），未从 entrypoint 复制任何身份。
- [x] 指针按原 `Waves` 嵌套数组定位：`/objects/{i}/objdata/Waves/{position}[/{index}]`，删除虚构的 `Entries` 段（旧版 7 段、现 6 段）；malformed 项保存原 JSON 值与 `value_kind`（number/boolean/null/list/object），不再用 `repr` 顶替。
- [x] walk/scope、共享 manager、40 条歧义与 resolved `raw_objdata` 全部保留；私有重生成差异：条目 29,817、resolved 29,765 / ambiguous 40 / missing 12，计数零变化，只有指针形状与 malformed 表示改变；新账本 `docs/evidence/wave-sources.json` 逐条记录 pointer/status/reference/alias/scope/targets 与 `activation_sha256`。
- [x] Run：OBB 套件 94 项（`test_wave_layouts.py` 21 例，含 200 条记录指针在真实解压流上解引用回同一引用、类型保留、伪身份被拒）；native 29/29、desktop 38/38、`artifacts.py --check` 1,831 行；静态波次的 `wave_manager` 合同仍为 `data_only`，引擎未消费。

### Task 5: 保留RTON输入门槛

**Files:** `native/src/rton.*`、rton/rton_budget/Android格式测试。
- [x] UID二进制、统一深度、固定节点及key复制前计费已通过；源码本轮未变。
- [x] C++2116/3私档为第五轮、Python2116全文为第六轮保留证据；本轮适用CTest通过，没有重新导出私人档，`migration_verified=false`。
- [ ] 仅解析器有变化才补适用独立语料核对；P10业务语义仍开放，不重新实现解析器。

### Task 6: 保留接触顺序

**Files:** `contact.hpp`、`battle.cpp`、targeting及攻击生命周期测试。
- [x] 第五轮完整Battle普通弹重叠probe保留：z3.9/4.1、shot3.9、Boss4.5时僵尸掉20、Boss满血；本轮相关CTest通过。
- [ ] 后续碰撞变化保留targeting/attack_lifecycle/row_attack_bounds/replay；PF源码共用路径，内部半宽不是原版几何，P05/P09另采样。

### Task 7: Windows默认入口与原生发行链

**主任务：** P11默认入口、P14.1/P14.2/P14.4/P14.6。**Files:** `native/src/main.cpp`、`battle_screen.{hpp,cpp}`、`native/CMakeLists.txt`；新增`tools/build_native_windows.ps1`、`installer/PvZ2SHUTTLE-native.iss`及必要的路径/打包测试。旧build_exe.ps1明确legacy，不能作为原生发行输入。
**Interfaces:** Windows无参调用现有`runFirstBattle(content, defaultSavePath(), false)`作为当前原生界面，最终由P11产品入口替换；扩展现有`bundledContentPath()`按可执行文件目录寻找`content/`，不依赖工作目录。保留全部CLI与显式smoke路径。staging统一含`PvZ2SHUTTLE.exe`、content、必要assets、licenses及运行库说明/部署文件。
- [x] **步骤1 RED：** 本轮fresh desktop无参数exit2并打印Usage；写无参启动、中文/空格路径和任意cwd的定位用例，以及缺资源的明确错误。Expected：双击进入当前原生界面，CLI继续有效；玩家无需输入content参数。
  - 已落地：`native/src/app_paths.{hpp,cpp}`（按 exe 目录解析 `content/`，`PVZ_CONTENT_ROOT` 可覆盖）、`main.cpp` 的 `argc==1` 原生路由（Windows 与其它桌面一致，`PVZ_SMOKE=1` 供无头测试）、`default_content_lookup` / `default_launch` 两个用例；缺资源时列出全部候选目录。
- [x] **步骤1 GREEN：** 接Windows无参路由、基于exe目录的资源定位和既有用户数据目录。Run：显式测试smoke、真实无参窗口/关闭一次、保存重启、非工程目录启动；不把固定一帧smoke当完整游玩验收。
  - 已落地：staging 里从 `C:\Windows` 与解压后的中文/空格便携目录无参启动均 exit 0；交互窗口与存档重启仍待手工签收（本轮无头只证明路由）。
- [x] **步骤2 RED→GREEN：** 本轮`cmake --install ... --prefix <私有stage>`exit0但stage空、无游戏EXE。增加Windows RUNTIME/content/assets/licenses安装规则；新脚本只编CMake Release再安装到独立staging，验证EXE与构建目标SHA一致，拒绝缺文件/旧Python产物。MSVCP140/VCRUNTIME140/140_1与UCRT策略需按真实dumpbin依赖部署/验收，不能假定干净机器已有。先生成明确标注开发状态的portable ZIP。
  - 已落地：`install(TARGETS … RUNTIME DESTINATION .)` + content/licenses + `InstallRequiredSystemLibraries`（runtime 直接在根目录，不再有 `bin/`）、`tools/build_native_windows.ps1`、`install_staging` 用例；staging 2,662 文件、EXE SHA 与构建产物一致；`build/dev-portable.zip` 解压到中文空格路径后无参启动通过。干净机器与 Windows 10 仍待验。
- [x] **步骤3 安装包：** ISS输入改为同一staging，快捷方式/安装后运行匹配默认入口；避免通配旧dist混入Python。ISCC 定位到 `C:\Users\xiemu\AppData\Local\Programs\Inno Setup 6\ISCC.exe`（第三个候选目录，前两处确实没有）。新增 `installer/PvZ2SHUTTLE-native.iss`（`#define Staging`，默认 `..\dist\native-dev`；per-user `{localappdata}\Programs`；快捷方式与 `[Run]` 都指向 `{app}\PvZ2SHUTTLE.exe`；**删除** `[UninstallDelete] {app}\save.json` 的 legacy 继承）与 `tools/build_installer.ps1`（先验 staging 必需文件/无 `bin\`/无 `*.pyd`，再调 ISCC，最后核对 setup 存在且 >1 MB 并打印 SHA-256），契约用例 `tools/dev/test_installer_script.py` 6 例（含“注释不得当作指令”“legacy dist 不得再作源”）。
  - 实测：`PvZ2SHUTTLE-native-26.10.1-setup.exe` 6,041,001 B、SHA-256 `3740A772EABA9EEB58E1E27D1910A38955FB8132B8FDF16706792399496598CE`；静默安装到临时目录 exit 0，`exe`/`content`/`content\levels\frontyard_1.json`/`licenses\SDL3.txt`/`vcruntime140.dll` 齐全、无 `bin\`、无 `*.pyd`；开始菜单快捷方式目标与工作目录均指向安装目录；从 `C:\Windows\System32` 无参启动 exit 0 并落帧 2,764,854 B；卸载 exit 0、安装目录消失、`%APPDATA%\PvZ2SHUTTLE\Native\save.json` 仍在。
- [ ] **步骤4 干净环境（部分）：** 已验：普通用户静默安装/卸载、升级-修复（同一 setup 连装两次 exit 0、EXE 摘要不变、只留一个 `unins000.exe`）、无参启动于任意 cwd、便携 ZIP 解压到中文带空格目录后无参启动、存档在 `%APPDATA%\PvZ2SHUTTLE\Native`。**仍待验**：Windows 10 实体/虚拟机、高 DPI 缩放、完整样板保存重启、资源导入流程；开发机为 Windows 11，不代替 Windows 10 证据。
- [ ] **步骤5 同提交：** 可审阅提交生成EXE/ZIP/Setup、版本/资源/依赖摘要与Windows构建日志；源、内容、原始组及发行文件一一对应。正式签收仍等待P13全范围；当前无原生安装物证明，不以历史Python Setup/ZIP替代。

### Task 8: 真实存档故障根因

**Files:** `save.cpp`、相关并发/失败恢复测试、确需时`run_with_dump.py`。
- [x] publish锁只算防御性措施，本轮回归通过，源码未变。
- [ ] 真实AccessDenied/0xC0000409失败时保存目标/临时文件、占用句柄/权限、匹配PDB栈与线程及首次日志；现有recordBattleWin guard已串行replace，不能用锁后通过证明两rename根因。
  - 本轮复现尝试：`level_progress` + `save_failure_diagnostics` 连续 10 轮全绿（0 失败），无法在本机复现历史 sharing 失败；`save_failure_test` 的共享锁用例仍证明“等待而非静默覆盖”的语义，RestartManager 诊断已内置。根因保持 open，不阻断其它 Windows 工作。
- [ ] 可达因果RED后最小修复，跑恢复/并发导入胜利/未知字段及原档保留；没有复现继续open，不阻断其他独立Windows工作。

## 完整Windows复刻的后续

- [ ] P01参考隔离与同版观察；所选P03入口/演员/模块切片闭合后做P04资源/音频与P05完整样板，不等待全量2070边/1743身份。
- [ ] 按P06–P13推广全部关卡/机制/角色/Boss、产品流程、长期进度/迁移、九类联网及独立回放，不把1797初始化当通过。
- [ ] P14.1/.2/.4/.5/.6/.7完成Windows同提交安装/便携与最终范围签收；P14.3为用户暂缓项，保持稳定ID且不进入当前Windows退出门槛。
