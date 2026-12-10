> **第十轮已更新，当前执行入口：[新计划](2026-11-16-windows-validation-followup-10.md)。下文保留第九轮事实。**

# Windows 原生客户端审核后实施计划

> **2026-11-16 第九轮。For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans，沿用用户已选的当前会话直接实施。保留Task1–8；Windows原生ZIP/Setup编译与打包无参smoke已过，仍未安装/交互/干净环境验收。基础门槛按本轮证据更新，不把已有实现或测试全绿当完整原版复刻。[剩余全范围清单](../../handoff/windows-remaining-2026-11-16.md)。

**Goal:** 在Windows10/11 x64交付可双击运行、来源可验证的原生C++客户端，继而按所选同版样板推进全部复刻内容。

**Architecture:** 保留C++20/SDL3/CMake及现有模拟/来源图；运行时全部C++。正式内容验证强制执行，开发fixture必须显式进入独立的不可信模式，不能靠删除文件切换模式。安装与便携共用同提交Release staging。

**Tech Stack:** MSVC19.44、CMake3.31.6、SDL3/SDL3_image、nlohmann/json、CTest；离线Python/ADB/Craft/Ghidra、ProcDump/CDB；Windows打包采用Inno Setup及ZIP，不新增Python运行时。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)的Windows范围及用户2026-11-15平台修订；[第九轮报告](../../audits/2026-11-16-windows-verification-9.md)、[81工作包](2026-11-12-complete-replica-execution-map.md)。用户后续范围指令优先于历史双平台条款。

## Global Constraints

- 当前只验收Windows10/11 x64安装程序和便携ZIP；暂缓平台保留历史ID，不进入当前阻塞或完成条件。
- 不reset/clean、不整体stage原包/私人档/dump；保留首次失败和未提交树。发行源码/内容/资源须绑定同提交。
- 本轮全新核心29/29、Windows桌面38/38、OBB94/94、dev18/18、RTON基础6/6通过；另有已复现CLI相对路径与缺optional文件失败，不能写成所有入口验收全绿。1809/1797/0/0不变。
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
| 3 | reviewed强制清单、实际已读字节、fixture降级、固定role映射已过 | 裸相对路径、缺optional文件、原始链/长度/类型/全ID核验、入口四态及读取旁路 |
| 4 | 波次真实原值与数组pointer修复、表重生成一致 | 真实归档路径/范围及完整激活边核验；运行时仍data_only |
| 5 | RTON语义/预算门槛通过 | 保留回归；业务迁移另在P10 |
| 6 | 完整Battle接触顺序本地通过 | 保留回归，原版几何另取证 |
| 7 | 原生stage/ZIP/Setup已生成；中文路径无参headless帧通过 | StageDir删除边界、真实安装/交互/保存重启/升级卸载、干净Win10/11与同提交签收 |
| 8 | 存档锁属防御措施，实际根因仍open | 真实句柄/栈与因果RED |

**当前顺序：Task3相对路径与缺文件门槛 → 原始来源严格核验及Task4 → Task7脚本边界与真实安装/交互验收；P01隔离和P04/P05完整同版样板并行推进。** 第一个样板通过后沿P06–P13推广全部内容，最后P14同提交正式交付。

### Task 1: 保留线程协议

**Files:** `native/tests/support/thread_group.hpp`、`thread_start_test.cpp`、`progress_test.cpp`。
- [x] 线程创建/worker异常、共同gate取消与join、并发进度回归保留，本轮全套通过。
- [ ] 接口变更后Run：`ctest --test-dir <windows-native> -C Release -R 'thread_start|level_progress|first_battle|save_failure' --output-on-failure`。Expected：无terminate/悬挂/丢进度；当前不安排重写。

### Task 2: 保留来源身份/范围门槛

**Files:** `catalog.{hpp,cpp}`、entrypoint_trust/requirement_trust测试。
- [x] 合法错误摘要、平移范围、file.hash_scope、缺/短file等局部门槛保留，1809条实际来源本轮零差异。
- [ ] 共用Task3核验的真实输入记录；修改后Run：entrypoint_trust/requirement_trust/catalog/level_support及1809原包记录比较。元数据相等不替代输入字节验证。

### Task 3: 关闭可信内容剩余边界

**Files/Interfaces:** `catalog.{hpp,cpp}`已有`ContentTrustMode{reviewed,fixture}`与`ContentReview::bytesOf/read`；复用`sha256OfBytes`。来源验证在`tools/obb/source_validation.py`，与sun生成器共享；`canonical_sources.hpp`固定摘要已真实接线。
- [x] reviewed缺inventory拒绝、已列level改字节拒绝、fixture显式选择且不升机制；固定role/path映射已实现，保持回归。
- [x] plants/zombies/worlds/levels及大部分native表已接入核字节后解析；capabilities二次读取及replay例外见步骤5。新清单/manifest与实际正例匹配。
- [ ] **1 相对路径RED→GREEN：** `--audit-levels content`当前exit1，`./content`及绝对路径exit0。先将content root转绝对规范路径再取parent，不能对空parent调用absolute；在catalog/path测试覆盖三种写法、中文路径、不同cwd和安装副本。Expected：同一内容同结果，真正错路径仍有明确诊断。最小修复后跑app_paths/catalog/content_trust/CLI及全套。
- [ ] **2 完整文件集合RED→GREEN：** 保留原inventory，只删`native/plantfood.json`，当前reviewed仍加载。正式模式在分支读取前核所有运行必需清单文件存在且字节匹配；明确真正可选项，不能以exists跳过已声明功能。对sun/manifest/plantfood/vases/bosses/railcarts等逐项缺文件设用例。保留可审计fixture，不把缺文件正式内容降级成reviewed。
- [ ] **3 原始来源RED→GREEN：** 新verify当前正例1809/900已核，但双改manifest/ledger激活SHA、伪declared、伪archive_path、两边同时漏同一level都能errors=[]；0改False且kind仍number也通过。已有`source-negative-results.json`输入可直接转测试。以真实OBB directory/全部预期ID、相邻starts与实际decoder消耗长度重算范围；按完整Modules图重建四态/全部候选/激活链，再比较ledger，不让两份声明互为真相。比较JSON实际类型和值，核object与pointer一致，拒重复/缺失/未知ID。
- [ ] **4 未完成语义保持open：** `sunDeclaration`仍默认absent、自由字符串、最后声明覆盖，须封闭四态并聚合全部声明；未知不同alias不能靠名字当actor。保留owner/source pointer/所有target定位，不只class集合。当前计划旧勾选不作关闭凭据。
- [ ] **5 统一读取：** `--replay-first`仍直接读`content/native/frontyard_1.json`未经ContentReview；capabilities核后重新按路径读取。将正式使用输入纳入同一字节合同，或明确仅显式fixture路径且不作正式/原版回放验收。对角色/数量/重复level等fixture元数据合同继续补齐，生产锚与fixture合同分层记录。
- [ ] Run：29项以上适用核心回归、全部路径/缺文件/来源负例与OBB；新源表先临时生成再核原字段，不因保持覆盖数接受错误值。不提升原版compared。

### Task 4: 完成波次真实来源链，再接运行消费

**Files:** `wave_layouts.py`、`test_wave_layouts.py`及共用source_validation；`content/native/waves.json`。
- [x] 去除虚构Entries段，嵌套数组pointer指向真实引用；malformed保存dict/list/0/bool/null原JSON，resolved保留raw_objdata；本轮正式表与临时生成相同。
- [x] 正例summary为1709 declared planned/4 scanned/96 no manager，29765引用resolved、40歧义、12缺失，1809份identity检查运行。
- [ ] `verify_identity`仍需独立核真实archive_entry.path与长度/流，不能拿同一输入绕回比较；补伪路径和截短后重算摘要负例。
- [ ] ledger须保存完整owner/source pointer/targets/status；未解析后续边不能丢，只存声明边数会让不同链得到相同activation SHA。补相同manager下UNKNOWN_A→UNKNOWN_B仍相同摘要的反例。
- [ ] 8229个未处理动作和781个僵尸别名（引擎仅识别19）仍需按P05/P07分批实现；静态波次表继续data_only，先所选样板而非一次性全库默认替代。Run：原始pointer解引用/源负例/临时生成及适用C++事件回放。

### Task 5: 保留RTON输入门槛

**Files:** `native/src/rton.*`、rton/rton_budget/Android格式测试。
- [x] UID二进制、统一深度、固定节点及key复制前计费已通过；源码本轮未变。
- [x] C++2116/3私档为第五轮、Python2116全文为第六轮保留证据；本轮适用CTest通过，没有重新导出私人档，`migration_verified=false`。
- [ ] 仅解析器有变化才补适用独立语料核对；P10业务语义仍开放，不重新实现解析器。

### Task 6: 保留接触顺序

**Files:** `contact.hpp`、`battle.cpp`、targeting及攻击生命周期测试。
- [x] 第五轮完整Battle普通弹重叠probe保留：z3.9/4.1、shot3.9、Boss4.5时僵尸掉20、Boss满血；本轮相关CTest通过。
- [ ] 后续碰撞变化保留targeting/attack_lifecycle/row_attack_bounds/replay；PF源码共用路径，内部半宽不是原版几何，P05/P09另采样。

### Task 7: 从开发发行物到Windows实际验收

**Files:** `tools/build_native_windows.ps1`、`tools/build_installer.ps1`、`installer/PvZ2SHUTTLE-native.iss`、`app_paths.*`、`main.cpp`、`battle_screen.*`及安装/路径测试。
- [x] 现有原生CMake install已组装content/许可证/VC运行库；本轮stage2662文件，EXE SHA与本次Release一致，便携ZIP和ISCC Setup均编译成功。
- [x] 中文目录中的打包EXE，无content环境覆盖、无参数、cwd不在包/工程目录，PVZ_SMOKE=1与dummy显示完成一帧；这是默认路由/定位验证，不是互动游玩。
- [ ] **1 脚本删除边界：** build_native_windows.ps1在删除StageDir前缺安全约束。先用无删除的参数校验函数测试root/repo/source/build/重叠输出路径拒绝；解析绝对路径并确认仅允许明确的独立stage，之后才删除。禁止执行真实危险反例。本轮只传经核实位于audit目录的绝对路径。
- [ ] **2 实际安装验收：** 新Setup尚未执行，先在独立干净Windows10/11环境验证普通用户安装、快捷方式双击、中文/空格路径、高DPI、资源导入/缺资源恢复、退出与保存重启；CLI保留。不要把string断言测试或headless帧当此项通过。
- [ ] **3 升级与数据：** 验证升级/修复/卸载默认保留用户档，旧Python导入、安装/portable迁移及两者数据目录策略；失败可恢复。不要拿个人原档做破坏性样本。
- [ ] **4 正式交付：** 数据/源码/依赖/许可证与包摘要固定到同一真实提交；当前仍脏树开发产物，不是正式完整版本。Windows性能/无Python/无ADB/干净VC运行库依赖必须在实际环境核验，正式发布等P13全范围签收。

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

## 第九轮执行记录（2026-11-16 晚）

- [x] Task 3 步骤 1（相对路径）：`ContentReview::normalizeRoot` 把内容根先绝对化再规范化，空路径退到父目录；`content`、`./content`、绝对路径三种写法都能加载，`content_trust` 覆盖。
- [x] Task 3 步骤 2（完整文件集合）：reviewed 模式在构造时检查清单里每个 `content/` 必需文件是否存在（`content/levels/` 除外，字节在读取时校验），删除 `native/plantfood.json` 现在抛 `is missing a listed file`。
- [x] Task 3 步骤 3（原始来源重算）：`tools/obb/source_validation.py` 增加 `rebuild()`、`payload_is_tight()`、`archive_paths()`；`--obb` 时按真实归档目录重建四态与候选并逐项类型严格比对，四条链路 `resolved 898 / no_dropper_declared 546 / unresolved 226 / ambiguous 139`，`errors: []`，payload 全部 tight。
- [x] Task 3 步骤 5（统一读取）：capabilities 直接解析刚校验过的字节；`--replay-first` 与正式入口都走 `catalog.firstBattleLevel()`，不再直读 `content/native/frontyard_1.json`。
- [x] Task 7 步骤 3 的脚本边界：`tools/build_native_windows.ps1` 新增 `Resolve-StageDir`，拒绝盘符根、仓库根、浅路径、仓库外路径与非 `dist\`/`build\` 目标，且守卫先于 `Remove-Item` 与安装；`tools/dev/test_stage_guard.py` 5 例覆盖（含「守卫先于删除」的结构断言）。
- [ ] Task 3 步骤 4（未完成语义）与 Task 7 步骤 4/5（干净机器、同提交签收）、Task 8（存档根因）仍 open。

验证：native 29/29（100.69 s）、desktop 38/38（128.08 s）、`tools/obb` 全部模块绿、`tools/dev` 23 项、`--audit-levels` 1,809 / playable 1,797 / mechanism 0（exit 0）。
