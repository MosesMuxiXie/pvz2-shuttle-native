# 原生 RTON 与 Android 存档格式读取

> 2026-11-13复验：2116文档与3真实档仍独立比较一致；8×防护可拒绝旧小样本，但未达到固定全局字符串/总节点预算，见[B05](../../audits/2026-11-13-native-reaudit.md)及[剩余计划Task5](2026-11-13-validation-followup.md)。下面勾选只代表原格式合同，不代表资源预算完整。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans。沿用当前会话直接实现，不改变已批准的引擎路线。

**Goal:** 原生 C++ 可读取同版 RTON/PlayerInfo 文档；迁移字段含义没有证据时保持未知，保留原档。

**Architecture:** 独立二进制解析器返回 JSON 值、RTON 版本和消耗字节。开发测试对全量原始文档和独立解码交叉核验；产品 CLI 只输出格式/对象类摘要，不输出个人档案字段值。

**Tech Stack:** C++20、现有 nlohmann_json、CMake/CTest。Python 仅用于离线交叉比较。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[持续实施 Task4/5](2026-11-11-verification-to-release.md)、[当前状态](../../audits/2026-11-12-fidelity-status.md)。

## Global Constraints / Review Focus

- Windows10/11 x64、macOS11+；不增加 Python 运行时依赖；macOS 仍只由 Actions 做 DMG 构建/内容验证。
- 原档不修改，不把 PlayerInfo 字段值提交到仓库或默认打印；读取成功不等于迁移成功。
- ASCII 与 Unicode 缓存独立，裸字符串不污染缓存；测试混合/越界引用。
- 零值、布尔、浮点、负数及数值 RTID 的字节序分别验证；JSON 不以 null 替代非有限浮点。
- 缺 DONE、截断、超长 varint、过深/过大容器及未知版本/标签必须明确拒绝。文件读取上限64MiB，嵌套256层、单容器1,000,000项。

### Task 1: 原生二进制读取

**Files:** 新建 `native/src/rton.{hpp,cpp}`、`native/tests/rton_test.cpp`；修改 `native/CMakeLists.txt`。

**Interfaces:** `RtonDocument decodeRton(std::span<const std::uint8_t>)` 返回 `version/value/used`；`readRtonFile(const std::filesystem::path&)` 保留同样结果并附文件字节数。

- [x] 先编写并观察失败：宽度/符号/布尔/浮点/空引用、命名与数值引用、两种缓存/裸字符串、嵌套/数组及损坏输入。
- [x] 实现严格边界读取；与既有解码表示相同，拒绝静默类型损失。
- [x] CTest 纯字节用例通过；本地用测试工具导出2116原文档和私人PlayerInfo，与独立结果做全字段/类型比较。原始内容只留本地。

### Task 2: 原生 Android 档案格式审计入口

**Files:** `native/src/main.cpp`、`native/tests/rton_test.cpp`、开发说明。

- [x] 增加 `--audit-android-save <path>`，仅报告 RTON版本/文件与载荷字节数/对象类/是否有PlayerInfo及 `migration_verified=false`。
- [x] 用真实本地1088字节样本验证；不能写入原生进度或将 n/c/wm 等短键未经证实地映射为姓名/货币/世界进度。
- [x] 运行适用逻辑/桌面检查和独立审阅；记录尚需字段反射、升级版本及不同模式档样本的后续工作。

2026-11-12 验证：原生21/21、桌面28/28；C++对2116个OBB文档及一个真实PlayerInfo与独立PyVZ2逐值/类型比较零差异。独立审阅的两项P2（冗余varint、非法UTF-8）均用畸形输入复现失败后修复，正常中文/四字节字符/二进制UID保持正确。本计划完成的是读取与格式审计；短字段语义、跨版本转换、进度导入及写回仍须后续独立合同。
