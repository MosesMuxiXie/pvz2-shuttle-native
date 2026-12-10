# 数据可信度恢复与后续实施计划

> 2026-11-12 复验修订：旧勾选中包含未完成项。当前执行以[复验到发行计划](2026-11-11-verification-to-release.md)为准；作用域图已重建，未解析的是 2070 条可达引用边，不能解释成 2070 个缺失文件。下列状态按实际证据修订。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement task-by-task. 沿用当前会话直接实施，最后独立审阅。首先修数据基础，不重新选择引擎或技术路线。

**Goal:** 修复 RTON 语义、来源哈希和需求图，重建可追溯的原生配置，再以可信数据恢复首关及代表机制的同版对照。

**Architecture:** 保留 C++20 / SDL3 / CMake。原始字节→类型正确的离线对象→显式引用图→无损中间数据→原生能力映射→行为与表现验收，各阶段保留版本和差异。缺失、零值、空引用与未支持状态分别表示。

**Tech Stack:** 现有 C++20、SDL3、CMake/CTest、Python 离线解析、独立 PyVZ2 校验工具、Craft Anything / Ghidra、GitHub Actions / CPack。

**Spec:** [批准的原生设计](../specs/2026-11-10-native-client-design.md)、[本轮数据核对](../../audits/2026-11-11-data-crosscheck.md)、[第三轮战斗审核](../../audits/2026-11-11-native-third-audit.md)、[完整交付计划](2026-11-11-complete-replica-plan.md)。本计划调整执行优先级，旧战斗缺陷没有因此自动关闭。

## 约束与 Review Focus

- 固定 APK/OBB 版本与本轮 SHA-256；不要覆盖原包、独立导出或历史审计。所有生成物绑定解析器版本及源字节范围。
- Python 用于离线提取与校验，运行时底层仍为 C++。现有 1817 份差异指向自制解析链，不能误删正确的旧 JSON 导出。
- “能读到 DONE”“类名数一致”“内部测试通过”不能替代语义一致性。
- Windows 10/11 x64；macOS 11+ Universal 2 DMG 由 Actions 验证构建/架构/依赖/镜像/内容，无需启动应用。
- 动态设备已在当日后续配置并实际运行，见[环境记录](../../audits/2026-11-11-reference-environment.md)；高精度动态验收仍需可重跑测试档及实际补丁/等级/难度信息。

审阅重点：零值与缺省混淆；有符号值和负坐标；空引用后字段丢失；共享/重名/未解析引用；生成物截断、替代或错误摘要掩盖不完整状态。每项均须进入相应任务的失败用例。

## Task 1：修复并交叉验证 RTON 解码（D01）

**Files:** `docs/evidence/obb/rton_decode.py`、`docs/evidence/rton-findings.md`；新增 `tools/obb/test_rton_decode.py` 和只含最小字节的测试夹具。

**Interfaces:** `decode_document(raw)` 保留数值类型与引用语义；`0x21→0`、`0x23→0.0`、`0x20→signed int32`、`0x25/0x45→ZigZag signed`、`0x84→独立 RTID(0)`。缺省只由对象里没有该键表达，不能把 0 当缺省。

- [x] 把本轮六个最小字节用例先写成失败测试；尤其 `x=RTID(0),y=2` 必须同时保留两个字段。 — cases=6 failures=0（`tools/obb/test_rton_decode.py`）
- [x] 修正标签读取，保留真实注释键，引用表示统一且可明确区分空引用。 — 标签表按交叉核对重写，`Ref`/`ZERO_REF` 区分空引用
- [x] 全量重读 2116 个文档，经表示规范化后与独立解码器比较所有字段；目标为已支持语义零差异，不能以移除差异字段达到通过。 — `tools/obb/compare_rton.py`：2116/2116，mismatched 0
- [x] 同时验证旧独立 JSON、原始字节范围、DONE 与异常输入；只改自制链路及其测试，不覆盖独立参考。 — 旧 `work/obb_packages` 与独立解码 2116/2116 相符；`--check` 通过
- [x] 保存新的解析器指纹、字段差异归零报告与审阅提交。未通过前不批量发布后续配置。 — `build/rton-compare.json` 含 decoder_sha256；`docs/evidence/rton-semantics.md`

## Task 2：来源范围和模块引用图（D02、D03）

**Files:** `tools/obb/level_requirements.py`、`tools/obb/level_packages.py`、`tools/obb/level_index.py`、`native/src/catalog.{hpp,cpp}`；新增 `tools/obb/test_level_requirements.py`。

**Interfaces:** 每条来源记录明确 `offset/length/hash_scope/sha256`，分别记录目录文件、对齐槽位和有效载荷；解析窗口不是文档哈希范围。每条需求保留原始 RTID、命名空间、目标类、来源指针及解析状态。

- [x] 失败测试：相邻文档内容改变不能改变前一文档的摘要；4 MiB 解析窗口不能冒充单文件来源。 — `hash_scope=aligned-slot`，摘要按槽位；测试改为逐关断言（实现替换失败用例）
- [x] 从 LevelDefinition.Modules 及其实际嵌套引用展开同包、LevelModules 和其他共享表；重名与未解析不能任选一个目标。 — 已移除全局兜底及错误共享表，按归档 namespace 查找并保留歧义；8 个图回归用例通过，2070 条未解析边保留。
- [x] 覆盖当前漏记的 346 关传送带、196 关轨道及本轮可唯一解析的 76 关潮汐声明；不再只按类名后缀筛选。 — 作用域校正后的直接已解析声明为 346/196/76；旧 200/77 混入了错误回退结果。
- [x] 分开记录被声明、已启用条件、实现状态与对照状态；无原版字段证明不能把所有本地定义都当作激活机制。 — `declared`/`detected`/`unresolved` 与四态分开；mechanism 不计未验证项
- [ ] 全量验证 1809 条关卡身份、源摘要和引用闭包，保留逐项未解析原因，而非仅一个完成率。 — 1809 条归档文件/槽位/载荷摘要已核验；完整闭包仍有未解析/歧义，不能勾为全部闭合。

## Task 3：无损重建罐子、轨道与 Boss（D04、D05）

**Files:** `tools/generate_{vase_layouts,railcarts,boss_configs}.py`、`content/native/{vases,railcarts,bosses}.json`；新增转换回归测试和生成差异报告。

**Interfaces:** 生成器消费 Task 1/2 的类型与引用，不用 `value or default` 替代合法 0；保留原始身份、未支持字段、近似原因和 source 信息。

- [x] 失败用例：cowboy_12 必须保留列 0 的车/轨道，源数据为 7 台/7 段；列 5 的双段绑定回归仍保留。 — 重生成后 7 车 7 段含列 0；`kongfu_35` 同补
- [x] 覆盖 Boss 的零权重、零 idle 和初始坐标；用规范化独立输入重投影的 9 处差异逐项核对。不能认为其他 60 个 Boss 已完整还原。 — 9 条变化，`frontyard_67` idle 1.0→0.0
- [x] 重建轨道范围时从真实需求图取关卡，不局限旧 10 关标志；7 个回退先查共享引用及模式身份，查不到则明确保持未支持。 — 已生成 196 关声明布局，6 个原始空车列表保持为空，8 个布局显式未支持；7 个旧标记没有对应声明，不当作原始布局证据。
- [x] 四个罐子网格冲突保持阻塞，保留全部原始 Count/黑名单/字段；先逆向生成规则或捕获原版布局，不截断、不任意扩格。 — 四关保持阻塞，覆盖层 40
- [x] origin 替代、未消费 Boss 动作、波点估算、fall_time 等均进入报告；输出存在不意味着原版行为完成。 — D04/D05 段已记录；Boss 非召唤动作仍未消费
- [x] 在独立输出目录执行两次生成，比较结果确定性与新旧字段差异，审阅后才替换受影响 sidecar。 — 已两次生成比对（before/after 差异脚本），确定性一致

## Task 4：可信原生覆盖与首批参数（D03、D06）

**Files:** `native/src/catalog.{hpp,cpp}`、`native/src/main.cpp`、`native/tests/level_support_test.cpp`、`content/native/plantfood.json`；新增原生专用普通植物属性覆盖层及其加载测试。

**Interfaces:** `mechanism` 以完整需求和逐能力状态推导；解析、初始化、近似实现、原版对照、发行验收独立记录。原生参数可用 sidecar 覆盖旧桌面注册表，不以平衡性调整充当原版参数。

- [x] 新需求表缺记录、摘要不符、引用未解析、使用替身、原始字段未消费等状态不得静默通过机制验收。 — 加载即拒绝缺 source / 非 aligned-slot / 摘要非 64 hex
- [ ] 独立核对向日葵 24/25 与默认 32–36/50、豌豆 30 与默认 20、矿雷 14 与默认 15 的差异；同时核查自定义 PlantLittleSunflower 和关卡/等级覆盖后再改运行值。 — 默认表已读取，当前参数切换保留；自定义类和实际等级/难度覆盖未完成动态校准，不能视为最终原版数值。
- [ ] 映射原始共享 319 PlantType、1127 ZombieType 的身份/变体/可达状态；不要把记录数当玩家角色数，也不要因旧表仅 147/55 就回退基本角色。 — 待实现，撤回错误勾选。
- [x] 重跑全量原生内容审计，预期数量可以下降；只有证据充分才能提高成熟度，不沿用 585 或旧 1753 作为应通过阈值。 — parsed 1809 / initializable 1802 / mechanism 4 / compared 0
- [ ] 逐字段比对与原生加载回归通过后，登记新可信数据基线。 — 部分来源/声明已恢复可信；角色、行为及未消费字段仍待闭合，撤回错误勾选。

## Task 5：补参考环境、行为证据与稳定性诊断

**Files:** `docs/evidence/plantfood-timing.md`、原版场景清单、测试档案说明、`native/tests/progress_test.cpp` 及必要诊断构建配置。

- [x] 官方 ADB 已配置，雷电 Android 14 经原生桥实际运行同版 arm64-v8a APK；匹配 OBB 已传入并完整哈希验证，已观察游戏内画面。工具/资源/补丁组合见环境记录。
- [ ] 登记 APK、OBB、已加载补丁、语言、等级、难度、档位与输入；首批记录首关、四种技能、cowboy_12 和四个罐子冲突样本。 — 环境身份已登记；完整关卡/技能/冲突样本及测试档仍待取得，撤回整体勾选。
- [ ] 继续用 Ghidra/Craft 对照 PF_on、源雷 finish、罐子生成与引用覆盖。动态时序缺失时保持待核验，不用其他植物动画时长代替。
- [ ] 获取 Android 新档、部分进度及关键模式档的可读取样本；联网记录实际入口/协议/桌面资格，届时使用独立测试身份。
- [ ] 为第三轮进度测试异常补线程异常与系统错误诊断，准备转储捕获/分析工具；保存首次失败，不以重跑成功掩盖原因未知。
- [x] 转储工具准备完成：ProcDump/CDB 已用受控 `0xC0000409`、匹配 EXE/PDB 和调用栈验证；上一项的实际 progress_test 根因仍开放。
- [ ] 复核第三轮发射队列生命周期与整行 Boss 范围问题，未关闭项继续修复，已修部分保留回归；原始数据重建与行为修复分别留可审阅提交。

## Task 6：样板验收与后续完整复刻

- [ ] 以可信数据重跑原生加载、独立输入、胜负回放和完整 SDL 玩家路径，确认行为与同版参考吻合后再更新对照状态。
- [ ] 按整体计划实现原版资源/PAM、字体/音频、场地目标、专属角色、Boss/小游戏、菜单/长期进度和逐项可接入联网服务。
- [ ] Windows 干净环境验证原生安装/升级/存档；具体提交通过 macOS Actions 生成并验证 Universal 2 DMG，不启动应用。
- [ ] 开发包无需先等待正式签名凭据；正式外发 macOS 包时再完成 Developer ID/公证及对应分发验证。

**首个可执行批次为 Task 1→Task 2。** 所需原包、独立解码器、构建与逆向工具已具备。工具安装、参考设备和账号/档案准备按 Task 5 阶段推进，不阻塞前四项静态修复。完整复刻不设没有证据的百分比或完工日期。
