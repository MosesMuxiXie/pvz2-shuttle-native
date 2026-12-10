# 第 18 轮批次 2/3：跨进程存档事务与启动/回放合同

日期：2026-11-18
基线：`docs/audits/2026-11-18-windows-verification-17.md`，APK 460 / data 460.9 / core 460.10
计划：`docs/superpowers/plans/2026-11-18-windows-native-followup.md` §2、§3

## 改动

| 文件 | 字节 | sha256 前 16 | 内容 |
| --- | --- | --- | --- |
| `native/src/save.cpp` | 15011 | `ff37db6a8ceb071b` | SaveLock：<save>.lock 上的进程间排他锁，覆盖整个读改写 |
| `native/tests/save_process_writer.cpp` | 4388 | `2d731a7c9429eeda` | 两个进程写同一档案的子进程夹具 |
| `native/tests/save_process_test.cpp` | 6473 | `b819c0efd535feb9` | 并发提交/重复提交/崩溃恢复/超时拒绝 |
| `native/src/replay.cpp` | 6684 | `f00e6520168ebafc` | 复用 decideStart；零 tick 与未开战不再产出回放头 |
| `native/tests/first_replay.cmake` | 3540 | `3327220159a9f30a` | 零 tick 空动作/零 tick 合法开始/unplayable 类别 |
| `native/tests/default_launch.cmake` | 4451 | `a54d61a257030f51` | 真实 install staging + 独立工作目录 + 三条用例 |
| `native/tests/first_battle_test.cpp` | 13974 | `7003dc36b5fef8ca` | Python v2/v3 版本合同与重复导入拒绝 |
| `native/tests/save_failure_test.cpp` | 7329 | `5d53eef4dafe6af5` | 写盘失败后字节不变、重试幂等 |
| `native/CMakeLists.txt` | 19021 | `740661b6936072e5` | 新增两个子进程夹具目标与 default_launch 新签名 |

## §2 跨进程存档事务

RED：审核第十七轮记录的三次 `save-process-probe` 全部丢失两笔提交中的一笔。抽成
`native/tests/save_process_test.cpp` 后，`ctest -R save_process_transaction` 复现
`the second commit is missing or duplicated`；根因是 `native/src/save.cpp` 只用
`static std::mutex`，两个进程各自读、合并、发布，后写覆盖前写。

GREEN：`class SaveLock` 在 `<save>.lock` 上取一把排他锁（Windows `LockFileEx`，
POSIX `flock`），`recordBattleWin` 与 `importPythonSave` 都在锁内完成整个读改写，发布路径
仍是同目录临时文件 + 原子替换。等待预算由 `PVZ_SAVE_LOCK_WAIT_MS` 控制，默认 30000 ms，
超时抛出 `"<path>.lock: the save is locked by another process (waited N ms)"`，进程退出后
锁随句柄释放，下一次提交可直接进入。

用例覆盖：两个进程同时提交 `original_sample:0`/`:1`（两笔都在、`coins 777` 保留，三次重复
一致）；`crash` 子进程留下锁文件后仍可提交；持锁期间以 150 ms 预算提交则退出码 1，并在
`<save>.error.txt` 中写明被另一个进程占用。

Python 合同：v2 导入后仍是 `version 2`、v3 仍是 3，`coins 42` 等未知字段原样保留；对已存在
目标再次导入被拒绝，目标与源文件都保持字节不变。写盘失败用例（只读目标）后文件字节不变且
不出现 `cowboy:6` 记录，清除只读位后连续两次重试成功且只留一条记录。

## §3 启动与回放合同

`native/src/replay.cpp` 在写出任何头之前调用 `decideStart`，把 `missing`/`untrusted`/
`unplayable` 作为同一套类别沿用；`actions` 为空或零 tick 且 tick 0 没有 `start` 直接失败；
tick 0 的动作执行后先看 `Battle::phase()`，仍在选卡即视为没有开战，不输出回放头。

`native/tests/first_replay.cmake` 三个边界：零 tick 空动作必须退出 1 且提示
`at least one action`；零 tick 带 `select`+`start` 必须退出 0 且事件里有
`"event":"battle_started"`；`carnival_79` 必须退出 1、错误含 `is unplayable`、输出里没有
`replay_header`。

`native/tests/default_launch.cmake` 改为真的跑 `cmake --install` 到 staging 目录，再从独立
工作目录、`--unset=PVZ_CONTENT_ROOT`、`PVZ_SMOKE_PNG` 指向本次运行的新文件启动：
A 打包数据启动成功且帧 ≥1000 字节；B `PVZ_CONTENT_ROOT` 指向含坏 `plants.json` 的目录时
失败并指出该覆盖根；C 把 staging 的 `content` 移走后启动失败并提示
`no content directory found`。此前该用例靠 CTest 提供的 `PVZ_SMOKE_PNG` 环境变量，帧检查
没有真正约束本次运行。

## 回归

| 项 | 结果 |
| --- | --- |
| 定向 `start_contract\|first_battle_replay\|recorded_battle_replay\|install_staging\|default_launch` | 6/6 通过（56.08 s） |
| 桌面全套 `-DPVZ_ENABLE_DESKTOP=ON` | 40/40 通过 |
| 核心全套 `-DPVZ_ENABLE_DESKTOP=OFF` | 31/31 通过 |
| C4819 | 两套均为 0 |

核心套首次重跑出现 `first_battle_replay` 失败（`a zero-tick replay with no actions was
accepted`），原因是该构建目录当时是补丁前的旧二进制；重新构建后 31/31 通过。桌面套在补丁
后重建，因此直接通过。

## 剩余差异

- `default_launch` 的 B 例断言从"必须点名 `plants.json`"放宽为"必须点名覆盖根"：实际失败
  来自该根的 `native/artifacts.json`（来源清单缺失），同样证明覆盖生效，且比点名某个固定
  文件更稳。
- 无源码目录、无开发依赖的 Win10/Win11 安装与升级仍在 §5，未做。
- 未提交任何 git commit。
