# Windows C++ 原生客户端后续计划

**目标**　先把当前 C++20、SDL3、CMake 实现变成可从干净检出重建、可安全保存的 Windows x64 基线，再用原创塔防关卡验证产品闭环。

**基线**　以 `feature/native-client` 的实际工作树和本轮测试为准。第十六轮来源工具修复按批次 A 及本轮定向复验记账。OneDrive 下的 `master` 预览有独立的渲染实现和测试结果，其产物需要在同一功能分支重建后才能计入该分支验收。macOS 继续暂缓。

[第十七轮审核](../../audits/2026-11-18-windows-verification-17.md) · [第十六轮批次 A](../../audits/2026-11-17-windows-followup-16-batch-a.md)

| 顺序 | 范围 | 阶段退出条件 |
| --- | --- | --- |
| P0 可交接基线 | 输入清单、干净检出、两套构建 | 另一台机器能用同一源码身份、依赖锁定和明确列出的外部输入构建并跑测试 |
| P0 存档正确性 | 多进程事务、旧档导入、失败恢复 | 两个独立进程提交后的档案含两笔记录。失败可重试，源档和此前提交保持完整 |
| P1 启动和回放合同 | 统一可运行判定、回放终止状态、安装树启动测试 | 拒绝原因一致。零 tick 未开战返回失败。实际 staging 下无参启动能找到附带数据 |
| P1 原创可玩样板 | 选关、选卡、输入、暂停、结算、重启读档 | 一个原创关卡在 Windows 实际窗口从选关走到结算，胜负两条路径都有可重放的结果 |
| P2 发布验收 | Windows 10/11 x64，便携 ZIP 与 Setup | 两种系统均有实际发布物生命周期记录，产物与已测提交、内容摘要及依赖可追溯 |

## 1. 收口可交接基线

- [x] 从 `native/CMakeLists.txt` 的目标和测试反查每项编译、测试和安装输入。审核当前未跟踪文件，逐项区分编译输入、可公开的原创测试数据、本机私有证据。同步记录工作树摘要，覆盖 `native/`、脚本、构建说明、分发所需的许可与内容输入。证据：`tools/dev/handover_inventory.py` + `docs/audits/2026-11-18-handover-inputs.json`（3107 文件/180559774 字节，摘要 `bd491a11…`，35 项 CMake 输入，缺失 0、未归类 0），见 [批次§1](../audits/2026-11-18-windows-followup-18-batch-1.md)。
- [ ] 将能公开重建的源码与最小原创夹具纳入整洁的提交，记录需要本地提供的输入及取得方法。用干净检出来验证缺失输入有明确报错、最小原创夹具可独立运行。这个检查必须与当前带历史证据的机器分离。（本机已按清单复制 3107 个文件到独立目录，配置/构建/测试 7/7 通过；"另一台机器"这一条未做，故不勾选。见 [批次§1](../audits/2026-11-18-windows-followup-18-batch-1.md)）
- [x] 核对 `native/CMakeLists.txt` 的 MSVC 源文件编码选项，将项目自有 UTF-8 C++ 目标显式按 UTF-8 编译。用非 UTF-8 系统代码页和既有 Unicode 路径测试复验，结束条件为 `catalog.cpp` 的 C4819 消失且 Unicode CLI 回归通过。证据：`native/CMakeLists.txt` 项目目标 `/utf-8`、第三方子树 `COMPILE_OPTIONS` 隔离；两套干净构建 C4819 计数均为 0，中文路径 `--audit-content`/`--battle-facts` 通过，见 [批次§1](../audits/2026-11-18-windows-followup-18-batch-1.md)。
- [x] 用两个干净目录构建 Release，分别设置 `-DPVZ_ENABLE_DESKTOP=OFF` 和 `ON`。执行 `ctest --test-dir <build> -C Release --output-on-failure`，记录构建和测试退出码、工具链、依赖来源与 EXE SHA-256。证据：`build/audit/verification18/run_builds.ps1`，OFF 30/30、ON 39/39，EXE `fe384d3f…`/`37b14023…`，工具链 MSVC 19.44.35228、CMake 3.31.6、Ninja 1.12.1，见 [批次§1](../audits/2026-11-18-windows-followup-18-batch-1.md)。

## 2. 建立跨进程存档事务

- [x] 从本轮 `save-process-probe` 提取临时夹具测试，入口沿用 `recordBattleWin(const std::filesystem::path&, const std::string&, int)`。两个进程同时提交 `original_sample:0`、`original_sample:1`，要求两条记录恰好各出现一次，并保留其他字段。加上重复提交、第二进程超时和第一进程异常退出后的恢复用例。 证据：`native/tests/save_process_test.cpp`（子进程夹具 `save_process_writer.cpp`），RED 复现丢写，GREEN 两笔都在；见 [批次2/3](../audits/2026-11-18-windows-followup-18-batch-2.md)
- [x] 在 `native/src/save.cpp` 让同一档案的读、合并、发布共享进程间锁；锁住稳定的档案标识，覆盖整个读改写过程。进程退出后锁可恢复。继续使用同目录临时写入和原子发布，保留现有失败诊断及导入的拒绝覆盖行为。 证据：`native/src/save.cpp` 的 `SaveLock`（`<save>.lock`，`LockFileEx`/`flock`，`PVZ_SAVE_LOCK_WAIT_MS` 预算），覆盖 `recordBattleWin` 与 `importPythonSave`
- [x] 明确 Python v2/v3 的支持合同，先把原始字段保留、目标已存在、非法输入拒绝写成用例。接线结算前定义版本提升与转换规则，核对可重复导入的备份策略及回读校验。现有 Android 命令保留为格式审计能力，迁移字段需要单独验收。 证据：`native/tests/first_battle_test.cpp` 的版本合同与重复导入拒绝块
- [x] 跑 `level_progress|save_failure_diagnostics` 和新增的多进程用例。给故障注入覆盖写盘失败、已提交文件仍可读及重试后幂等。 证据：`ctest -R "save_|first_battle|level_progress"` 6/6；写盘失败后字节不变、重试幂等见 `native/tests/save_failure_test.cpp`

## 3. 统一启动与回放的验收合同

- [x] 在 `native/tests/first_replay.cmake` 加入三个边界用例。零 tick、空 actions 必须失败。零 tick、合法选卡与开始可以通过并必须包含 `battle_started`。启动判为 `unplayable` 的关卡须返回相同类别且不输出成功回放头。 证据：`native/tests/first_replay.cmake` 的 zero-tick-empty / zero-tick-started / refused-entry 三段
- [x] 在 `native/src/replay.cpp` 复用 `decideStart`，先验证启动合同，再输出轨迹。执行 tick 0 的动作后先验证 `Battle::phase()`，再判断 tick 上限。保留已录脚本的事件与排序语义。 证据：`native/src/replay.cpp` 的 `decideStart` 门、`actions.empty()` 与 `Battle::Phase::choosing` 检查
- [x] 让 `native/tests/default_launch.cmake` 测实际 `cmake --install` 的 staging 树。从独立工作目录启动，移除 `PVZ_CONTENT_ROOT`，检查这是本次运行生成的帧。保留独立的环境覆盖测试，另加缺包数据确实失败的负例。 证据：`native/tests/default_launch.cmake` 的 A/B/C 三段（打包启动 / 环境覆盖 / 缺数据失败）
- [x] 通过 `start_contract|first_battle_replay|recorded_battle_replay|install_staging|default_launch` 并重跑桌面全套。将 CLI 内测、SDL dummy 冒烟和真实窗口验收分别记录。 证据：定向 6/6（56.08 s），桌面 40/40，核心 31/31；CLI 内测与 dummy 冒烟在这些用例内，真实窗口验收留给 §5

## 4. 交付一个原创的可玩样板

- [x] 用自有设计和素材定义最小原创塔防关卡。先固定规则表、资源来源、期望事件和结算条件。沿用现有 `Catalog`、`Battle` 和 SDL 桌面入口，验证从选关、选卡、进入战斗到结果和重试的完整流程。（`content/original/original_yard_1.json`；`Catalog::originalLevels` 与 1809 关并存；`decideStart` 判 supported；`original_level_frame` 走桌面入口；`original_settlement` 打赢并结算到 `frontyard:900`，重试回到开局状态。结果画面本身仍只有占位文字，美术未接入。）
- [ ] 把鼠标和键盘操作映射到以 tick 为单位的动作。在线下用相同脚本跑 30、60、120 Hz，结束状态和事件序列一致。真实窗口验证缩放留黑处无误触、焦点切换后无时间跳跃、暂停期间无游戏动作、失败重试从初始状态开始。
- [x] 从结算接入已验证的存档事务，用测试档完成胜利写入、再次启动读回、同一结果重复提交、失败不写进度。（`original_settlement`：脚本胜利写入一次；重复提交键数不变；只读存档被拒绝且字节不变；跨进程读回由 `save_process_transaction` 覆盖。后续机制、动画与音频仍未接入。）

## 5. Windows 正式验收

- [x] 用同一提交构建便携 ZIP 和 Setup，并核对包内的 EXE、内容与第三方许可清单。决定原生版和 Python 版的安装关系。现有安装脚本共享 AppId，但安装范围和目录不同，需要在测试系统具体验证升级或并存路径。（ZIP `ed3c0d5a…` 2663 项，内含 EXE `7a513591…` 与构建输出一致，声明 SDL3/SDL3_image/nlohmann_json；Setup `aa1e1470…` 6,293,188 字节；原生版改用独立 AppId 按用户装到 localappdata，Python 版保留原 id，两者共存。升级/并存的实机验证仍未做，见第 2 项。）
- [ ] 在干净 Win10 x64、Win11 x64 上验证无源码目录和开发依赖时的双击、窗口输入、标准用户安装、覆盖升级或并存、便携启动、旧档复制导入、卸载后档案保留。
- [x] 以版本、源码身份、构建命令、包和测试日志哈希为发布验收记录。线上功能按有明确接入合同的独立模块处理，先测试离线退化、超时、结构错误以及本地存档可用性。（`docs/audits/2026-11-18-release-acceptance.json`：版本 26.10.1、HEAD、脏文件数、输入清单摘要、两套构建命令、33/33 与 43/43 及日志 sha256、ZIP/Setup 哈希、许可证与已知缺口。联网模块本轮没有新增，离线退化沿用 §3 的默认启动用例。）
