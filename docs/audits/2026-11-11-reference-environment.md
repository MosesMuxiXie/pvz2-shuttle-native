# 原版参考与 Windows 诊断环境配置记录

日期：2026-11-11，Asia/Shanghai。范围为工具配置、原版启动验证和下一批工作准备；不代表数据语义错误、战斗缺陷或整体复刻已经完成。

## 实测结果

- 雷电实例 0 通过 `emulator-5554` 在线，Android 14，1600×900 / 240 dpi。设备报告 x86_64/arm64-v8a 等 ABI，使用 `libhoudini.so` 原生桥；实际进入 `com.popcap.PvZ2.PvZ2GameActivity`，已观察到游戏内草坪、植物、僵尸和动画画面。兼容性结论来自运行结果，不能只按 ABI 字符串判断。
- 已安装 APK 拉取后与项目原版 SHA-256 相同，版本 26.10.1 / versionCode 460，无需重新安装或清除用户数据。
- 最初标准 OBB 目录不存在。已传入匹配的 2,095,579,136 字节 OBB，设备端完整 SHA-256 与原包相同，传输日志保存在 `build/environment/obb-push.log`。
- 首次游戏资源初始化出现“请重启”提示；正常退出后再次从启动器进入。通知权限选择不允许，出生年月页面由用户自行完成，随后游戏正常渲染。没有更改 BIOS 或重装系统组件来处理旧的虚拟化状态读数。
- 环境检查 `build/environment/verified.json` 为 `ready=true`，`errors=[]`；Craft Anything 确认 ADB 可用，Ghidra/JDK/JADX/Apktool 均有已发现的入口。
- 受控 `__fastfail(7)` 程序成功生成 MDMP，异常流为 `0xC0000409`；CDB 使用匹配 PDB 定位到 `pvz_dump_probe!main`。这验证诊断链路，**不证明历史 progress_test 间歇失败的根因已经定位**。

## 工具与持久配置

| 工具 | 实测版本/配置 |
| --- | --- |
| 官方 Android Platform-Tools | ADB 37.0.1-15733141，协议 1.0.41；Google 签名有效 |
| 雷电 | LDPlayer14，14.0.34.1；实例 0，既有服务可与上述 ADB 通信 |
| ProcDump x64 | 12.02；Microsoft 签名有效，已接受 EULA，单进程异常捕获验证通过 |
| CDB / 经典 WinDbg | x64 10.0.26100.7705；Microsoft 签名有效，已验证 dump/PDB 调用栈 |
| Craft Anything | 0.6.0；显式设置 ADB、Java、Ghidra install_dir/java_home |
| Ghidra / Java | 12.1.4_PUBLIC / JDK 21.0.12.1；Headless 入口已实际执行 |
| JADX / Apktool | 通过 Craft 的校验下载安装；CLI 版本分别为 1.5.6 / 3.0.3 |
| C++ / CMake / Python | MSVC 19.44、CMake 3.31.6-msvc6、Python 3.12.14；受控 C++ 探针已本机构建 |

下载文件最初位于 `D:/Downloads`。ADB 和 ProcDump 已复制到稳定用户缓存 `~/.codex/tools/pvz-shuttle/`，不依赖下载目录继续存在。ADB/ProcDump/CDB 目录已追加到用户 PATH，原 PATH 快照在 `build/environment/user-path-before.txt`。已打开的进程可能仍持有旧 PATH，使用项目环境入口即可立即生效。

WinDbg 新版官方 CDN 和 winget 下载返回 HTTP 403；没有把下载失败当作安装完成。改用已签名 Windows SDK 安装器，仅下载 Debuggers layout，再行政解包 x64 调试工具到用户缓存。最终 CDB 路径为 `~/.codex/tools/pvz-shuttle/debugger/Windows Kits/10/Debuggers/x64/cdb.exe`，无需注册全局事后调试器、安装整套 SDK 或重启系统。来源依据：[微软调试器说明](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/)、[微软 SDK Debuggers 安装示例](https://github.com/microsoft/ebpf-for-windows/blob/main/.github/skills/debug-crash-dump/SKILL.md)。

本地路径配置在 `~/.codex/tools/pvz-shuttle/environment.json`；仓库只提供模板及脚本，见 [tools/dev](../../tools/dev/README.md)。配置不包含账号密码、IMEI、IMSI 或 Android ID。没有把原包、完整 dump、原始应用日志和私人存档加入版本控制。

## 必须区分的参考版本

| 来源 | 本轮实际身份 |
| --- | --- |
| 安装 APK | 26.10.1 / 460；SHA-256 `0b7a281f4a61a1c5b98b8e91a6ec237ca687a0aadd16b7057b1cbb0bf5d20adf` |
| 已部署原始 OBB | 2,095,579,136 字节；SHA-256 `b0173af535fd0b596f2b928ff43f755482cc2b1498136d12c20f5405cf28f371` |
| 外置核心 `files/libczProject.so` | 5,375,824 字节；SHA-256 `d27b48d848f6552500eab05b46694c515548a4ff442211f03a590a2f3f3b8bf9` |
| 启动器显示/版本记录 | 初次界面为核心 Build 451.0；在线检查自动更新后显示核心 Build 460.9；`current_ver.txt` 是 `460.1` |
| 可选数据增量 | 界面提示 `460.1 → 460.2 → 460.9`、11.9 MB，已取消，未应用到当前 OBB |

“同一个 APK”不足以证明运行补丁相同。APK 内旧 ELF、此前静态反编译结果、外置新核心及 OBB 要分别保留；不能覆盖旧 Ghidra 项目后直接沿用旧地址/技能 tick 结论。后续若应用增量更新，先保存这份基线，再单独创建升级后的完整资源/核心清单。启动器“禁止联网”曾临时勾选；该项须在每次联网采样前确认，不能据断网设置判断服务不可用。

## 可复用入口及验证证据

在仓库根目录：

```powershell
. ./tools/dev/Enter-DevEnvironment.ps1
python tools/dev/check_environment.py --verify-obb
python tools/dev/start_reference.py
python tools/dev/capture_reference.py --label sample --verify-obb --record-seconds 30
```

`check_environment.py` 核验路径、Craft ADB、安装包指纹及设备 OBB；`capture_reference.py` 保存唯一采样目录、上下文、画面、可选视频、包 PID 日志、核心库及 SHA-256 清单，并检查采样前后关键版本是否变化。录屏没有音频，不能按名义帧率直接认定 tick 精度。

主要本地证据：

- `build/environment/verified.json`、`craft-adb-ready.json`、`craft-engines-final.json`：当前检查结果。
- `build/reference/20261111T114818Z-rendered-gameplay-0e12d0c4/`：用户完成出生年月后，游戏实际渲染画面及 4 秒录屏、日志、核心、清单。场景/等级/存档等尚未完整登记，属于环境冒烟证据，不是关卡对照通过。
- `build/environment/final-dump-smoke/20261111T115052Z-pvz_dump_probe-6bda9867/`：受控异常 dump、EXE/PDB 快照、UTF-8 日志及 CDB 符号调用栈。自动校验异常码、符号和文件快照通过。
- `build/environment/ghidra-headless.log`：实际执行的 Headless 入口帮助输出。JADX 对指定 GameActivity 的单类查找未解析到类，不将这次失败记录为已经完成 APK Java 逆向；工具安装/版本验证与目标解析结果分开记录。

## 后续仍要取得的信息

工具基础现已可用。尚待工作取得的是：可重跑场景及输入、植物等级/难度/装扮、测试档来源和各模式解锁档、精确事件/音频时间基准、已加载补丁来源映射、登录/云档/活动的真实入口与独立测试身份。这些不是需要重新寻找 APK/OBB 的理由。

当前模拟器曾报告 Google Play 登录 API `SERVICE_INVALID`；这仅说明该模拟器中的 Google 组件路径失败，不能推论 SHUTTLE 的登录、云档或活动停服。公开版本/更新检查已实际响应，其余服务逐项验证。需要函数级动态追踪时再配置与模拟器 ABI 匹配的 Frida；需要解密流量时再配置独立测试代理及证书。本轮未安装这些附加组件或改设备信任库。

下一批按 [参考采样与数据修复实施计划](../superpowers/plans/2026-11-11-reference-capture-and-data-repair.md)执行。现有数据差异和战斗缺陷仍开放；本轮没有修改游戏运行时、重跑全套战斗测试或重新触发 macOS Actions。

## 2026-11-11 晚：登记运行时实际参数（更正）

`docs/evidence/reference/2026-11-11-environment.json` 记录了当前实例的实际读数：

- 序列号 `emulator-5554`，Android 14 / SDK 34，语言 `zh-CN`，屏幕 1600x900 @ 240 dpi，宿主为 LDPlayer14 实例 0。
- **`ro.product.cpu.abi = x86_64`**——本文前面的「arm64-v8a」判断在当前实例上不成立，arm64 结论只能来自真机，不能从这台模拟器推断；`ro.product.model = 2509FPN0BC` 与厂商 `XIAOMI` 同样是模拟器伪装值。
- 包 `com.ea.game.pvz2_shu` 的 `versionName=26.10.1`、`versionCode=460`；宿主 APK SHA-256 `0b7a281f4a61a1c5b98b8e91a6ec237ca687a0aadd16b7057b1cbb0bf5d20adf`（48,005,393 B），设备 OBB 为 `main.460.com.ea.game.pvz2_shu.obb`。
- 启动器入口 `per.SmallPeaShota.PVZ2Home.HomeActivity`；启动时弹出「增量更新 460.1 → 460.2 → 460.9」，已选择取消以保持 460 证据版本。
- 目前只观察到主界面与标题画面，尚未进入战斗取样；首关、四种技能、`cowboy_12` 与四个罐子冲突样本仍待录制。
