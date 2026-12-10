# 2026-11-18 第十七轮 Windows 原生客户端审核

本轮审核基于 `feature/native-client` 当前工作树，HEAD 为 `abcca37fde3fd06b01856779d43c65dc0885280c`。从两个新的构建目录编译了当前源码。开始时有 24 个已跟踪文件被修改、338 个未跟踪文件，其中包括当前 CMake 引用的 `app_paths.cpp`、`module_contracts.cpp` 和 `rton.cpp`。仅凭 HEAD 会检出较早的实现。OneDrive 下的 `master` 是另一套预览，本轮也复跑了其核心 7/7、桌面 12/12，功能分支采用下表的独立结果。

[后续实施计划](../superpowers/plans/2026-11-18-windows-native-followup.md) · [第十六轮批次 A](2026-11-17-windows-followup-16-batch-a.md)

## 审核发现

| 优先级 | 发现 | 实测及影响 |
| --- | --- | --- |
| P1 | [存档事务只在进程内串行化](../../native/src/save.cpp#L257) | 用本轮新构建的核心库链接测试程序。两个独立进程同时对同一个已存在的合成档调用 `recordBattleWin`，分别记录两个通关键。三次均为两个进程退出 0，最终只有一个键。现有 `level_progress` 的并发用例使用同一进程中的线程。 |
| P2 | [零 tick 绕过启动校验](../../native/src/replay.cpp#L100) | `{"seed":1,"ticks":0,"actions":[]}` 退出 0，只输出一个 `replay_header`。把 ticks 改成 1，退出 1 并报 `battle must start at tick zero`。终止条件先于 phase 校验。 |
| P2 | [命名回放与桌面入口的启动判定不一致](../../native/src/replay.cpp#L68) | 同一个现有不可开局条目在 `--start-contract` 返回 `unplayable`，回放却先输出 header，再在构造 `Battle` 时失败。此次样本仍被拒绝，但脚本消费者拿不到统一的拒绝类别。 |
| P2 | [默认启动 CTest 使用源码树内容覆盖](../../native/tests/default_launch.cmake#L18) | 测试复制 EXE 后设置 `PVZ_CONTENT_ROOT`。随安装附带内容找不到时该测试仍可能通过。本轮独立 staging 测试从外部目录、清除该环境变量、无参启动成功，说明现有 staging 可启动，自动回归仍有缺口。 |
| P3 | [MSVC 源文件编码告警](../../native/CMakeLists.txt#L18) | 核心 Release 报 C4819，系统代码页 936。项目当前只对个别测试目标显式指定 UTF-8。现有 Unicode 路径测试通过。 |

## 新执行的验证

环境为 Windows 11 Pro x64（build 26300）、MSVC 19.44、Visual Studio 2022 Build Tools，构建复用本机已解包的依赖源码。构建目录和可执行文件均为新生成。

| 检查 | 结果 | 本机记录 |
| --- | --- | --- |
| 核心 Release，SDL 关闭 | 构建成功，CTest **30/30** | [构建](../../build/audit/verification17-20261118T014039Z/native-build.log) · [CTest](../../build/audit/verification17-20261118T014039Z/native-ctest.log) |
| 桌面 Release，SDL 开启 | 构建成功，CTest **39/39** | [构建](../../build/audit/verification17-20261118T014039Z/desktop-build.log) · [CTest](../../build/audit/verification17-20261118T014039Z/desktop-ctest.log) |
| 独立 staging 无参启动 | 暂存 EXE 与新构建哈希相同。SDL dummy 退出 0，生成 2,764,854 字节 BMP | [启动记录](../../build/audit/verification17-20261118T014039Z/manual-stage-smoke.log) |
| Python 定向回归 | dev **49/49**、content version **24/24**、sun droppers **33/33** | [dev](../../build/audit/verification17-20261118T014039Z/dev-tests.log) · [版本历史](../../build/audit/verification17-20261118T014039Z/content-version-tests.log) · [来源判定](../../build/audit/verification17-20261118T014039Z/sun-droppers-tests.log) |
| 双进程存档 | **3/3 复现丢记录** | [探针源码](../../build/audit/verification17-20261118T014039Z/save-process-probe/probe.py) · [结果](../../build/audit/verification17-20261118T014039Z/save-process-probe.log) |
| Python v2 合成档 | 源文件哈希保持、未知字段保留、重复导入拒绝。目标仍为 v2；该入口当前只复制已校验的字段 | [输入](../../build/audit/verification17-20261118T014039Z/legacy-version2-fixture.json) · [输出](../../build/audit/verification17-20261118T014039Z/imported-fixture.json) |
| 当前目录统计 | `parsed=1809`、`initializable=1797`、`mechanism=0`、`compared=0`。12 条初始化阻塞为 Boss 2、轨道 5、罐子 5 | [审计输出](../../build/audit/verification17-20261118T014039Z/audit-levels.json) |

[审核输入 SHA-256](../../build/audit/verification17-20261118T014039Z/review-inputs.json) · [开始时的工作树状态](../../build/audit/verification17-20261118T014039Z/repository-status.txt)

## 交接与结论范围

第十六轮主报告早于批次 A。递归关系、清单 schema、报告冻结输入和 A→B→A 历史已在批次 A 留有修复证据。本轮复跑其中两个定向模块和全部 dev 测试。批次 A 的全量 OBB 169 项及真实数据验证继续归于该批次。

本轮 C++ 验证覆盖当前工作树的构建、内部回归和 SDL dummy 冒烟。Windows 真实窗口交互、ZIP/Setup 构建及安装生命周期、Win10 和 macOS 仍无本轮验收结果。游戏内容统计只说明目录和初始化状态，原版对照计数仍为零。后续优先固定干净检出的构建基线并修复进度写入，再用原创关卡覆盖真实窗口的输入、结算和重启读档。

本轮新增审核与计划文档。探针、测试档和构建产物位于忽略的 `build/`，已有源码、历史记录和发布入口均未改动。
