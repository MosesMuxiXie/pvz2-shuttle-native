# 2026-11-19 Windows C++ 原生工程审核

官网截至 2026-11-19 标示的最新公开版本为 **v26.10.1**，新闻索引列出的版本公告日期是 2026-10-01。仓库 `VERSION` 同为 `26.10.1`。当前本轮可验收的范围是原生工程、原创玩法样板与 Windows 开发包。[游戏下载页](https://pvz2shuttle.cn/?lang=zh-CN) · [官方公告索引](https://pvz2shuttle.cn/news/?lang=zh-CN)

本轮以本机 `feature/native-client` 工作树为准，HEAD 为 `abcca37fde3fd06b01856779d43c65dc0885280c`。复验使用上一轮后生成的 `build/release20/Release`，其 EXE 哈希与便携 ZIP 内 EXE 一致。另一台机器的重建与安装验收继续暂缓。

[后续计划](../superpowers/plans/2026-11-19-windows-native-quality-followup.md) · [第十九轮报告](2026-11-18-windows-verification-19.md) · [已有开发包记录](../../build/audit/verification20-local/release-record.json)

## 本轮发现

| 优先级 | 发现 | 证据与影响 |
| --- | --- | --- |
| P1 | 并发导入后的通关写入仍会失败 | 现有桌面测试首跑全部通过。用相同 EXE 在不同测试目录单独运行 `first_battle_test` 五次，其中一次在内部第 23 轮失败。该轮导入已成功，随后 `MoveFileExW` 返回 Win32 5，600 次后放弃，Restart Manager 无持有者报告。测试档仍存在。谁或什么条件阻挡替换仍待确认。[保存实现](../../native/src/save.cpp#L125) · [五次结果](../../build/audit/recheck-20261119/first-battle-runs.log) · [失败轨迹](../../build/audit/recheck-20261119/first-battle-1/存档/concurrent-trace.json) |
| P1 | 发布输入清单遗漏实际使用的依赖源码 | 当前 2,721 项仓库输入通过复核。发布 CMake 实际通过三个 `FETCHCONTENT_SOURCE_DIR_*` 路径消费本地依赖。合成目录探针修改同一类本地依赖后，`verify` 仍返回 `complete: true`。现有摘要可以证明输入清单覆盖的文件仍一致，无法绑定依赖源码字节。[收集器](../../tools/dev/release_inputs.py#L21) · [实际 CMake 缓存](../../build/release20/CMakeCache.txt) · [探针](../../build/audit/recheck-20261119/input-scope-probe.log) |
| P2 | 空目录也可以生成成功的发布输入清单 | 临时空目录中 `freeze` 返回 `complete: true`、零条输入。流程需要校验必需构建和打包文件存在，才能将冻结清单作为发布门槛。[收集器](../../tools/dev/release_inputs.py#L106) · [探针](../../build/audit/recheck-20261119/input-scope-probe.log) |
| 待验收 | 真实窗口和重启读档 | 源码已处理最小化和失焦暂停，自动测试已核对暂存包的默认样板入口和作者标题。30/60/120 Hz 用例覆盖三波和结算，使用预先分配的模拟步数。此次验证覆盖模拟流程与冒烟，真实时钟、失焦恢复、胜利后退出重启并在界面读回进度仍需本机实测。[窗口事件](../../native/src/battle_screen.cpp#L498) · [固定步长测试](../../native/tests/original_sample_test.cpp) |

## 新复验结果

| 检查 | 结果 |
| --- | --- |
| 桌面 Release CTest | **43/43**，包括句柄超时回归、回放、原创样板和暂存包无参启动。[CTest](../../build/audit/recheck-20261119/desktop-ctest.log) |
| 开发工具测试 | **64/64**。第十九轮的清单扫描和安装断言在当前全套中通过。[unittest](../../build/audit/recheck-20261119/dev.log) |
| 并发保存隔离复跑 | **4/5**，一轮失败已留轨迹。锁超时回归通过，与替换失败分别跟踪。[隔离复跑](../../build/audit/recheck-20261119/first-battle-runs.log) |
| 现有包和仓库输入 | ZIP、Setup 的大小和哈希匹配已有记录，ZIP 内 EXE 哈希匹配受测 EXE。仓库输入清单 **2,721** 项匹配。[包比对](../../build/audit/recheck-20261119/artifact-hashes.log) · [输入复核](../../build/audit/recheck-20261119/release-verify.log) |
| 内容状态 | `parsed=1809`、`initializable=1797`、`mechanism=0`、`compared=0`。这些是本机内容审计的状态计数。[审计 JSON](../../build/audit/recheck-20261119/level-audit.json) |

本轮新增审核与计划文档。复用了已构建的 Release，重新执行测试并保留失败证据，未重新生成 ZIP 或 Setup，也未执行安装和卸载。
