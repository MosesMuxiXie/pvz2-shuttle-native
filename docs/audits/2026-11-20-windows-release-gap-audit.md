# 2026-11-20 Windows 候选包与交付缺口审核

本轮复验 `feature/native-client` 当前工作树的 `release22`。使用现有二进制和合成临时档。另一台机器继续暂缓。

[原创 PC 版交付计划](../superpowers/plans/2026-11-20-original-pc-release-readiness.md) · [上一批窗口与打包记录](2026-11-20-cross-runtime-validation-results.md)

## 本机复验

| 检查 | 结果 |
| --- | --- |
| Windows Release | 桌面 CTest **43/43**，开发工具 **67/67**。现有导入竞争用例通过。 [CTest](../../build/audit/recheck-20261120/desktop-ctest.log) · [开发工具](../../build/audit/recheck-20261120/dev.log) |
| 开发包 | ZIP 内、暂存目录和受测 EXE 的 SHA-256 一致。ZIP 与 Setup 的摘要与上一批记录一致。 [包与测试产物](../../build/audit/recheck-20261120/save-package-probe.log) |
| 发布输入 | 完整清单复核通过，2,721 项仓库输入匹配。上一批清单另含三个依赖树的摘要。 [清单复核](../../build/audit/recheck-20261120/release-inputs-verify.json) |
| 窗口流程 | 上一批已有候选 EXE 的窗口缩放、留黑区点击、暂停恢复及失败重试证据。其胜利和重启试验使用了另一份最小夹具构建。本轮未重做窗口或安装。 [上一批窗口证据](2026-11-20-cross-runtime-validation-results.md) |

## 发布前要补的回归

| 优先级 | 问题 | 证据与影响 |
| --- | --- | --- |
| P0 | 恢复失败会删除备份 | 只读且损坏的合成旧档提供有效的同名 `.bak`。执行 `--import-save`，原档摘要保持、CLI 返回 0、目标档生成，但备份消失。恢复路径忽略复制结果并删除备份。若复制失败，应保留可恢复的副本并报告状态。 [复现](../../build/audit/recheck-20261120/save-package-probe.log) · [存档代码](../../native/src/save.cpp#L485) |
| P1 | 发布验证接受缺依赖条目的清单 | 从发布清单的临时副本移除全部三个 `dependencies` 条目。验证仍返回 0 和 `complete: true`。现有验证检查清单中列出的树，须核对构建实际声明的必需集合。 [验证输出](../../build/audit/recheck-20261120/release-verify-missing-deps.json) · [校验代码](../../tools/dev/release_inputs.py#L232) |
| P1 | 现有重启证据没有证明界面读回进度 | 实测记录表明同档重启进入选卡且哈希保持。代码检查表明档案读取函数由导入和提交调用，默认窗口入口只保留存档路径。仍需跑一次同一候选从通关、退出到重启显示已完成关卡的流程。 [运行记录](2026-11-20-cross-runtime-validation-results.md) · [窗口入口](../../native/src/battle_screen.cpp#L464) |
| P1 | 自有内容还依赖旧内容目录 | 当前加载器先要求旧类目注册表与非空 `levels/`，此后才读取 `original/`。首个可发布的原创样板需要能由独立的自有注册表、关卡和资源包启动。 [目录加载](../../native/src/catalog.cpp#L488) |

## 工具和用户可补充的材料

本机已具备 CMake、MSVC、CTest、Python 和 Inno Setup，现有构建与安装包记录可复验。比工具更直接的缺口是原创首发规格和素材。请优先提供核心规则、首发关卡与模式数量、通关解锁流程。如果手头有自制或明确可用于新游戏的图像、字体、音频，附来源、授权说明和原始文件。首关流程可先使用占位资源。

Android 实测是单独的跨环境验收。本机可发现 ADB、Java 和 `javac`。工作树中未发现自有 Android 测试程序，未找到已配置的 Android SDK 或可直接使用的 Gradle。此项恢复后可使用已有的自有测试程序源码，或按跨环境计划制作一个最小程序，再配置所需 Android 构建工具。Windows 本机工程工作可独立推进。 [工具盘点](../../build/audit/recheck-20261120/android-tool-status.json) · [跨环境计划](../superpowers/plans/2026-11-19-cross-runtime-validation.md)
