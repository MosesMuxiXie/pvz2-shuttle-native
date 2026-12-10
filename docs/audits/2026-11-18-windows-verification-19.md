# 2026-11-18 第十九轮 Windows 本机审核

本轮以 `feature/native-client` 的第十八轮后工作树为准，HEAD 仍是 `abcca37fde3fd06b01856779d43c65dc0885280c`。验证在本机 Windows 11 x64 完成，另一台机器的重建与系统验收暂缓。采用新的 MSVC 19.44 / CMake 3.31.6-msvc6 / Ninja Release 构建目录，依赖复用本机已解包源码。

[本机后续计划](../superpowers/plans/2026-11-18-windows-local-followup-19.md) · [第十八轮存档与回放交接](2026-11-18-windows-followup-18-batch-2.md) · [第十八轮开发包记录](2026-11-18-release-acceptance.json)

## 审核发现

| 优先级 | 发现 | 实测 |
| --- | --- | --- |
| P1 | [Win32 并发导入与首次通关偶发保存失败](../../native/src/save.cpp#L124) | 桌面首跑 `first_battle` 在 `concurrent.json` 上遇到 Win32 5，替换重试 600 次后失败，诊断未找到持有者。换三份独立夹具复跑，同样失败 1 次。首次失败和复跑 2 的错误一致，持有者或底层触发条件仍待定位。 |
| P1 | [锁等待失败泄漏句柄](../../native/src/save.cpp#L169) | 在本轮核心库上模拟文件锁冲突。同一进程 12 次超时，Windows 进程句柄数 135→147，解除锁后能保存。构造函数中的 `wait()` 抛出前已打开句柄，未构造完成的 `SaveLock` 不会调用析构。 |
| P1 | [输入清单进入本应排除的构建树](../../tools/dev/handover_inventory.py#L123) | `Path.rglob` 遍历到历史 SDL3 框架，`is_file()` 先于路径排除，Windows 拒绝访问。开发工具全套和清单模块单跑均复现。 |
| P1 | [发布记录引用早期输入清单](2026-11-18-release-acceptance.json) | 对 `native/`、`content/`、`tools/`、`installer/` 核对清单的 2,794 项，17 项内容已变，5 项新增，0 项缺失。新增项含原创关卡和跨进程存档测试。两包文件及 ZIP 内 EXE 的 SHA-256 与发布记录一致。现有包的身份可核对，关联的源码清单需要在同一次发行构建中重做。 |
| P2 | [安装测试仍断言旧 AppId](../../tools/dev/test_installer_script.py#L26) | 两个失败。一个把解释旧版 `{autopf}` 的注释当有效指令，另一个把原生 AppId 固定为旧 Python 版的值。当前脚本的有效指令为独立产品 ID、按用户安装。 |
| P2 | [最小化期间战斗仍推进](../../native/src/battle_screen.cpp#L478) | 真实窗口选卡、开战和手动暂停成功。暂停时点击阳光，阳光仍为 400。恢复后最小化约 47 秒，重新激活时从 `WAVE 0/3` 推进到 `2/3`。事件循环未处理失焦或最小化暂停。 |
| P2 | [原创关卡启动判断跳过引擎支持检查](../../native/src/catalog.cpp#L1450) | 在内存克隆的原创样板上声明需要特殊布局、移除布局。继续返回 `allowed=1, category=supported`，但构造战斗报缺少布局。另有产品入口缺口，便携包无参走既有首关，原创样板须用 `--play-level` 指定。 |

## 本轮验证

| 项目 | 结果 | 证据 |
| --- | --- | --- |
| 核心 Release | 编译成功，CTest **33/33**。跨进程合并、回放、原创样板和结算用例均通过 | [核心日志](../../build/audit/verification19-local/native-ctest.log) |
| 桌面 Release | 编译成功，首跑 **41/43**。1 失败、1 因依赖未运行。暂存包默认启动和原创帧用例通过 | [桌面首跑](../../build/audit/verification19-local/desktop-ctest.log) |
| 定向隔离复跑 | `first_battle` 三次两过一败。用成功夹具独立比较胜负两份回放，比较通过 | [失败复跑](../../build/audit/verification19-local/first-battle-repeat-2.log) · [回放退出码](../../build/audit/verification19-local/recorded-replay-independent.log) |
| 开发工具 | **52/55**，2 项断言失败、1 项清单扫描异常 | [全套](../../build/audit/verification19-local/dev-tests.log) · [清单单跑](../../build/audit/verification19-local/inventory-tests-isolated.log) |
| 便携 ZIP | 实际解压到本机临时树。从另一个工作目录无参启动和显式原创入口均产生 2,764,854 字节帧 | [冒烟](../../build/audit/verification19-local/portable-smoke.log) · [摘要核对](../../build/audit/verification19-local/release-input-audit.json) |
| Windows 句柄和原创启动 | **12 次超时多出 12 个句柄**，原创负例被标为可运行后构造失败 | [锁探针](../../build/audit/verification19-local/save-handle-probe.log) · [原创入口探针](../../build/audit/verification19-local/original-gate-probe.log) |
| 内容审计 | `parsed=1809`，`initializable=1797`，`mechanism=0`，`compared=0` | [统计](../../build/audit/verification19-local/audit-levels.json) |

本机真实窗口使用与上一轮 ZIP 内 EXE 哈希一致的本地二进制，显式指定原创关卡和临时存档。选卡界面显示 `FRONTYARD / DAY 901`，棋盘为五行，首波前的画面显示开局阳光 400 和三波。现有 30/60/120 Hz 测试直接安排等量 `Battle::step()`，运行到第 1,200 tick，早于第一波。用户可见标题、真实窗口计时、焦点恢复、留黑区输入和胜利后重启读档仍在本机待办。

本轮完成的是产品代码审核、源码回归、当前便携包冒烟和计划更新。Setup 仅重新核对已编译文件的哈希，未在本机安装，也未进行升级或卸载。未改动产品源码和真实进度。先收口保存失败与开发工具回归，再用当次输入清单重建开发包，最后补完原创样板的默认入口和窗口验收。
