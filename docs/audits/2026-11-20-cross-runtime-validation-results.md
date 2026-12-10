# 原创塔防：Windows 本机验收记录（2026-11-20）

候选包：`dist/native-release22/PvZ2SHUTTLE.exe`
程序摘要：`sha256 83228f8d656783f2355f1b352c808451df4db4059feee679cd4a0f5905de21c3`
冻结输入：`build/audit/verification22-local/release-inputs.json`，digest
`cf0972dfe70ddff4e93980c87b350e6316587e093a0057ded29c7ca6782db414`（2721 项）
工具：Python 3.12.14、cmake version 3.31.6-msvc6
依赖树：SDL3 release-3.2.28（2054 文件，`10d8282ca12c6484…`）、SDL3_image release-3.2.4
（358 文件，`b755a30ced973cc2…`）、nlohmann_json v3.12.0（1163 文件，`4a47be79d7d8a0ee…`）
内容清单：`--audit-levels` 解析 1809 关；原创入口 `original_yard_1` 的
`--start-contract` 为 `allowed=true category=supported`，`reasons=[] approximations=[]`。

用例状态沿用 `待基线`、`待执行`、`通过`、`失败`、`暂缓`。原始产物全部在
`build/audit/verification21-local/` 与 `build/audit/verification22-local/`。

## 逐项结果

| ID | 状态 | 输入 / 预期 | 实测与证据 |
| --- | --- | --- | --- |
| FMT-01 | 暂缓 | 合成 RTON 记录与期望 JSON | Android 模拟器未运行；本机没有自有测试程序，不能记通过 |
| FMT-02 | 暂缓 | 缺尾标记、无效文本、超预算 | 同上；静态读取器的旧证据不替代本轮运行证据 |
| SIM-01 | 通过 | `original_yard_1`、seed 7、固定事件序列、180 s | `original_sample_test`：tick 8024、waves 3、events 240、phase lost、corpus 1809；日志 `build/audit/verification22-local/jitter-run.log` |
| SIM-02 | 通过 | 30/60/120 Hz 与不规则 0/2/1 帧间隔，各 10 800 tick | 四档 tick/sun/phase/plants/events/digest 完全一致；测试经 `jitter-build.log` 重建后 exit 0 |
| DESK-01 | 通过 | 1280×720 与 800×600 视口、留黑区点击、最小化 30 s、显式恢复 | 800×600 时 640×360 逻辑画面上下各 75 px 黑边；点击上方黑边记录 `x=327.4 y=-30.3`，plants 仍 0。候选 EXE `83228f8d…` 实跑：第一波后（tick 1867、waves 1）最小化 30 s，`minimized` 与 `restored` 均为 tick 1867；空格恢复后 tick 1867→2114。`desk-facts.jsonl`、`desk-letterbox.png`、`desk-planted.png`、`desk-restored.png` |
| SAVE-01 | 通过 | 合成 `minimal_win` / `minimal_lost`，胜利后重启 | 胜利 tick 951、waves 1；存档 `{"completed":["frontyard:949"],"version":3}`，sha256 `3fd031e5…`；同档重启进入 choosing，哈希不变。失败 tick 937、waves 2，R 后 `retry`、phase choosing、tick 0。候选 EXE 在 `original_yard_1` 真窗口无操作至 tick 8024 失败并记录 `lost`，R 后记录 `retry` |
| SAVE-02 | 通过 | 32 轮并发 ×5、固定顺序 200 轮 ×5、强制原地覆盖 | 无硬失败；锁超时句柄 delta=0；强制回退 4 次 `inplace ok bytes=149`，`.bak` 清零；`save_process_test`、`first_battle_test`、`build/audit/verification21-local/regress/run1..5` |
| PKG-01 | 通过 | 新 ZIP 与 Setup，实际发布包 | ZIP `sha256 fc4d0b1f…`，包内 EXE 摘要等于受测 EXE；解压后无参 smoke 得 `entry=original_yard_1`、`title=Native Yard - Trial 1`；Setup `sha256 d14139ca…`，旧版→新版覆盖安装后 EXE 变为受测摘要，卸载后 EXE 消失 |

## 同一候选二进制的覆盖

候选 EXE `83228f8d…` 在真窗口完成了：无参进入原创样板（ZIP 解压后的 smoke）、
`original_yard_1` 选卡/开局/种植、800×600 留黑区点击、跨首波最小化与恢复、失败与重试、
退出。真窗口的“胜利 + 重启读档”用的是同一份源码的夹具构建（内容清单为
`minimal-content`，EXE 摘要不同），因为候选包的内容清单只接受已审核的 1809 关，
不能加载临时 `minimal_win`。胜利规则本身由候选构建的 `original_settlement` 与
`original_sample_test` 覆盖；这一差异按“已知差异”保留，不合并成一条通过。

## 首次失败与修正

- 不规则帧首版只跑 3 600 帧（3 600 tick），与固定 60 Hz 的 10 800 tick 不同，测试按预期失败；
  改为 10 800 帧（模式 0/2/1 平均每帧 1 tick）后四档一致。
- 真窗口脚本首版用“最小化前快照”对比恢复后的 tick，期间游戏仍在推进 48 tick，判据误报；
  改用 `minimized` 与 `restored` 两条事实对照，二者同为 1867。该误报保留在
  `build/audit/verification22-local/window/desk-steps.log`，不修改原始记录。
- 窗口驱动从 `mouse_event` 改为向窗口投递 `WM_*BUTTON*`/`WM_KEY*`，避免后台会话焦点
  争用；点击坐标仍由 `SDL_ConvertEventToRenderCoordinates` 转换，与玩家路径一致。

## 暂缓项

- 音效：本机客户端没有音频后端（`native/src` 中无 `SDL_OpenAudio`/`Mix_OpenAudio`，
  链接项也没有混音器），本轮只核对画面、文本与帧。音频验收需先有输出设备与混音实现。
- Android 模拟器：自有测试程序尚未接入，FMT-01/FMT-02 与模拟器侧 SIM/DESK 用例保持暂缓。
- 异机重建、Win10/Win11 干净安装：按主计划暂缓，未计入本轮通过。

## 复现

```powershell
# 输入与构建
python tools/dev/release_inputs.py verify --root . --manifest build/audit/verification22-local/release-inputs.json
cmake --build build/release22 --config Release
ctest --test-dir build/release22 -C Release --output-on-failure

# 包内候选
Expand-Archive dist/PvZ2SHUTTLE-native-26.10.1.zip build/audit/verification22-local/zip-extract -Force
$env:PVZ_SMOKE=1; $env:PVZ_SMOKE_FACTS="facts.json"
build/audit/verification22-local/zip-extract/PvZ2SHUTTLE.exe

# 真窗口
powershell -ExecutionPolicy Bypass -File build/audit/verification22-local/window_desk.ps1
```
