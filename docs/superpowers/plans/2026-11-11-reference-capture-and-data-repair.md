# 参考采样与数据修复实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. 沿用已选择的当前会话直接实施方式。

**Goal:** 使用已配置并实际运行的同版参考环境，先恢复数据可信度，再取得可重跑的首关/技能/特殊模式证据及原生稳定性诊断。

**Architecture:** C++20 / SDL3 / CMake 路线保持不变；离线数据修复和 Android 参考采样分别保存来源，汇入逐字段/逐事件对照矩阵。机器配置留在用户目录，原包/核心/录像/dump 在独立忽略目录保存，审阅摘要进入仓库。

**Tech Stack:** MSVC/CTest、Python 离线工具、官方 ADB、LDPlayer14 原生桥、Craft Anything/Ghidra/JADX/Apktool、ProcDump/CDB、GitHub Actions/CPack。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[本轮环境记录](../../audits/2026-11-11-reference-environment.md)、[数据可信度恢复计划](2026-11-11-data-fidelity-recovery.md)、[第三轮后计划](2026-11-11-post-third-audit-plan.md)、[整体交付计划](2026-11-11-complete-replica-plan.md)。本文补齐执行条件及批次排序，不关闭旧缺陷。

## Global Constraints

- 运行时全部 C++；Python、Android 和逆向工具仅用于开发与原版对照。
- 固定 APK 26.10.1 / versionCode 460；APK、OBB、外置核心、已加载补丁分别登记 SHA-256，升级另建基线。
- 保留当前未提交工作；工具配置、截图和参考包不作为游戏逻辑已修复的证明。
- Windows 10/11 x64；macOS 11+ Universal 2 DMG 由 GitHub Actions 构建并检查架构、依赖、镜像与内容，无需启动应用。
- 联网逐项核实；仅对经核实不可接入的服务明确标注，不把模拟器 Google 组件失败等同于原版服务不可用。

## Review Focus

1. APK 不变而核心/OBB 已更新：Task 1 的前后指纹与升级分组阻止混样。
2. 零值、负数、空 RTID 吞字段：Task 2 的六个最小输入及 2116 文档全字段对照覆盖。
3. 日志缺失的间歇 fail-fast：Task 3 必须保存首次失败和匹配 EXE/PDB，重跑成功不能关闭根因。
4. 模拟器帧抖动、录屏无音频、等级/补丁未登记：Task 4 不据单次视频反推精确 tick。
5. 更新接口成功却误报全部联网完成：Task 5 每项记录入口、前提、结果和失败边界。

## Task 0：环境入口（本轮已完成）

**Files:** `tools/dev/{Enter-DevEnvironment.ps1,env_common.py,check_environment.py,start_reference.py,capture_reference.py,run_with_dump.py,environment.example.json,README.md}`。

**Interfaces:** `PVZ_DEV_CONFIG` 指向 schema 1 本地 JSON；`check_environment.py --verify-obb` 输出 `ready/errors/reference`；采样和转储各有唯一目录及 `manifest.json`。

- [x] ADB/ProcDump 稳定路径与用户 PATH；Craft 的 ADB/Ghidra/Java 显式入口；JADX/Apktool 就绪。
- [x] 实际连接已安装同版 APK，补齐并完整核验 OBB；用户完成首次年龄页面，观察到游戏内画面。
- [x] 截图、4 秒录屏、包 PID 日志、核心与摘要清单落盘，工具环境检查通过。
- [x] 受控 `0xC0000409` → ProcDump → EXE/PDB 快照 → CDB 符号栈的验证通过。

## Task 1：建立不会混用补丁的参考档案

**Files:** 新建 `docs/evidence/reference-scenarios.md`、`docs/evidence/reference-builds.json`；必要时扩展 `tools/dev/capture_reference.py` 的上下文验证。

**Interfaces:** 每个样本关联 `apk_sha256/obb_sha256/external_core_sha256/data_version_record/context/files`；等级、难度、装扮、档案来源、输入、录制条件单独记录，未知保持未知。

- [ ] 登记原始 OBB 460.1 + 外置核心 Build 460.9 的当前组合；APK 内旧核心另列静态基线。对比旧 ELF 和新核心导出/构建身份，为新核心另建 Ghidra 工程。
- [ ] 保存可用测试档导出及完整资源清单，再决定是否建立 460.9 数据增量组合；不得覆盖旧 OBB 或把两组合样本放进同一对照组。
- [ ] 用已有清单验证采样前后摘要一致；故意使用不同包版本/修改测试配置摘要时，采样须拒绝并保留 `complete=false`。只在独立配置副本验证拒绝路径。
- [ ] 记录新档与模式档的取得/导出方式；不清除现有档案。使用脚本采样一组有完整上下文的启动→菜单→场景结果。

**验收：** 任何样本可追到确切运行组合；环境冒烟样本不冒充关卡/技能通过。后续静态 Task 2 不必等待所有测试档齐备。

## Task 2：先恢复数据语义和来源图

**Files/Interfaces:** 按数据可信度恢复计划 Task 1–4 的精确文件与接口执行，首先是 `docs/evidence/obb/rton_decode.py`、`tools/obb/test_rton_decode.py`，随后是 `level_requirements.py/level_packages.py` 及三个 sidecar 生成器。

- [ ] 六个最小失败用例固定 `0x21=0`、`0x23=0.0`、`0x20=signed32`、`0x25/0x45=ZigZag signed`、`0x84=独立空 RTID`，验证空引用后下一字段不丢失。
- [ ] 修复后对同一份 2116 原文档与独立 PyVZ2 全字段比较，目标为已支持语义零差异；保存差异报告，不覆盖独立参考导出。
- [ ] 修正 1809 来源记录的摘要范围，展开实际 Modules 引用；覆盖漏记的 346 关传送带、196 关轨道及本轮可唯一解析的 76 关潮汐声明。
- [ ] 无损重建：cowboy_12 的 7 车/7 轨含列 0；逐项复核 9 个受输入语义影响的 Boss；四个罐子冲突继续显式阻塞，不能截断或扩格凑数。
- [ ] 原生审计消费可信来源及需求，重新登记成熟度；不固定旧的 1802/585 作为必须通过阈值，`compared` 仍由实际对照证据决定。

**验收：** 静态字段差异归零、生成确定性及来源校验通过，才替换受影响 sidecar。此项是下一次游戏数据实现的首批工作。

## Task 3：用已就绪工具定位 progress_test 间歇异常

**Files:** `native/tests/progress_test.cpp`、必要时 `native/src/save.cpp`、`native/CMakeLists.txt`；沿用第三轮后计划 T01 的线程异常接口与失败用例。

- [ ] 在独立目录配置 `cmake -S native -B build/progress-diagnostics -DPVZ_ENABLE_DESKTOP=OFF -A x64`，构建 `cmake --build build/progress-diagnostics --config RelWithDebInfo --target progress_test`。
- [ ] 运行 `python tools/dev/run_with_dump.py --exe build/progress-diagnostics/RelWithDebInfo/progress_test.exe --analyze -- content "build/progress-diagnostics/progress fixtures"`，绑定源码/输入/内容摘要，每次夹具目录独立。
- [ ] 保存首次异常，区分线程未捕获异常、夹具冲突、Windows 文件锁或实际存档缺陷；若未复现，只交付诊断能力并保持根因开放。
- [ ] 按证据增加失败→通过回归；验证所有线程 join、失败诊断含路径/系统码，再运行适用的逻辑及桌面检查。

**验收：** 原始失败有可解释证据及对应回归；受控探针抓取成功或多次重跑通过均不能替代根因结论。

## Task 4：首批高精度场景采样与原生差异收敛

**Files:** `docs/evidence/reference-scenarios.md`、`docs/evidence/plantfood-timing.md`、对应 C++ 行为/输入/回放测试及单独的差异清单。

- [ ] 首关从入口、选卡/开局至胜负和奖励；登记普通阳光、单发伤害、随机攻击间隔、矿雷武装与实际等级/关卡覆盖，解决 D06 的默认值与自定义类关系。
- [ ] 四种入门技能逐一采样；重点补射手 PF_on 及源雷完成回调，结合新核心反编译和事件证据，不能把录屏时长直接改写成 43/92 tick 的证明。
- [ ] cowboy_12 验证 7 车/7 轨、列 0 及列 5 双段绑定；记录 egypt_57、future_54、future_65、heian_28 的罐子 Count/区域/黑名单实际生成结果。
- [ ] 复核并修复来源移除后的排队发射、整行技能跨排伤害 Boss，保留未中断连发和正常面积攻击回归。
- [ ] 先做事件/画面/输入分项差异，再更新各项对照状态；音频另采有时间基准的素材。需要精确函数回调时再引入 ABI 匹配的动态追踪工具。

**验收：** 每个已通过项都有同组合原版样本、原生回放和可解释差异；未取得样本或仍近似的项明确开放。

## Task 5：联网及完整复刻后续门槛

**Files:** 服务状态证据表、联网实现/错误反馈及原有整体交付计划中的各模块文件。

- [ ] 先查实启动器“禁止联网”状态，以独立测试身份逐一确认登录、云档、活动、更新的入口、协议、桌面接入前提及超时/断网/重试反馈。
- [ ] 当前仅有版本/更新响应与 Google 组件失败证据；不得提前宣称云档/活动可用或停服。需要流量解析时再准备独立代理/证书环境，不改日常系统信任设置。
- [ ] 按整体计划补原版资源/PAM/音频、角色与场地模块、专属 Boss/小游戏、菜单/长期进度、真实联网及 Android 存档兼容；每类保留样板和全量身份映射。
- [ ] 可审阅提交在 Windows 干净环境验证安装/升级/存档；再由该提交触发 macOS Actions，生成并验证 Universal 2 DMG。macOS 不执行启动测试，正式外发再核实 Developer ID/公证凭据。

**下一批顺序：Task 1 最小指纹档案 → Task 2 数据修复；Task 3 随首次诊断构建开展。Task 4 由可信数据及可访问测试档驱动，Task 5 逐服务/模块推进。** 不用工具数量、初始化关卡数或没有证据的百分比表示“完美复刻”进度。
