# 原版参考与原生诊断环境

> 当前参考已由用户明确切换至APK460/data460.9/core460.10；见[活跃清单](../../docs/evidence/active-reference.json)和[切换报告](../../docs/audits/2026-11-16-data4609-baseline-switch.md)。当前配置匹配检查通过；旧日期说明仅历史。环境入口同时导出wave所需的流/decoder pins；历史缺pin配置请另开终端。

这些 Python/PowerShell 脚本仅用于离线开发和取证；发行客户端仍为 C++。本机实测状态见 [2026-11-11 环境记录](../../docs/audits/2026-11-11-reference-environment.md)。

机器路径保存在用户目录 `.codex/tools/pvz-shuttle/environment.json`，不进入仓库；另一台机器可复制 `environment.example.json` 后填写实际路径。`PVZ_DEV_CONFIG` 可指定其他配置。原包、核心库、录像、日志和 dump 默认只落在已忽略的 `build/`，审阅脱敏摘要后再归档到证据目录。

在仓库根目录打开 PowerShell：

```powershell
. ./tools/dev/Enter-DevEnvironment.ps1
python tools/dev/check_environment.py --verify-obb
python tools/dev/start_reference.py
```

环境入口配置当前 PowerShell 的 ADB、ProcDump、CMake、Python、JDK 和 CDB 路径，以及 `JAVA_HOME`、`GHIDRA_INSTALL_DIR`、`ANDROID_SERIAL`。它不改系统级 Java 或默认调试器。本机 ADB/ProcDump/CDB 另外加入了用户 PATH，新打开的终端生效；已打开的终端直接使用上面的入口。

`start_reference.py` 在需要时启动配置的雷电实例，等待该实例的 ADB，不重启共享 ADB 服务；确认已安装 APK 指纹、OBB 大小后打开启动器。它不代替完整 OBB 哈希核验，也不承诺已进入关卡。首次资源初始化曾提示重启，正常退出后再启动即可；年龄页面由用户完成，已有档案不清除。

## 原版采样

准备场景时先记录实际关卡、植物等级、难度、装扮、随机条件、输入及测试档来源，保存为 JSON，使用 `--context` 带入。缺失内容保留 `unrecorded`，不能当作已核实。脚本不会安装更新、清空日志或重置存档。

```powershell
python tools/dev/capture_reference.py --label frontyard-1 --context build/reference-context.json --verify-obb --record-seconds 30
```

每次新建唯一目录，包含画面、可选 MP4、当前包 PID 的 logcat、APK/OBB/外置核心身份和文件 SHA-256 清单。核心库会拉取一份，采样前后检查 APK、核心、数据版本记录和 OBB 大小是否变化。`--verify-obb` 在采样前计算完整 OBB 哈希；长录像或可能触发更新的场景应在结束后再运行完整检查。仅移除本次创建的远端临时截图/录像。

Android `screenrecord` **不含音频**，也不保证恒定帧率；录屏适合画面和事件先后，精确 tick/回调需结合 Ghidra/Craft、事件日志、帧时间戳和多次测量。音频对照另做带时间基准的采集。屏幕 1600×900、240 dpi；记录其他分辨率或刷新率时在场景上下文补齐设置。

启动器会自动检查核心与数据更新。2026-11-11 记录的组合是 APK 26.10.1(460)、原始 OBB/数据记录 460.1、外置核心界面 Build 460.9；可选 11.9 MB OBB 增量更新未应用。不要只按 APK 版本合并样本。后续若升级，先保存升级前完整组合，再建立新目录和清单。启动器“禁止联网”勾选曾用于离线启动，不等于服务停服；联网测试前确认此开关已关闭。

## 原生崩溃取证

为待诊断目标使用含匹配 PDB 的构建，例如 `RelWithDebInfo`。保留二进制、PDB、源码提交、工作区差异及输入/内容摘要。示例目标应替换为实际测试可执行文件：

```powershell
python tools/dev/run_with_dump.py --exe build/progress-diagnostics/RelWithDebInfo/progress_test.exe --timeout 300 --analyze -- content 'build/progress-diagnostics/progress fixtures'
```

如需给目标传参，放在 `--` 之后，且测试夹具目录应独立于其他运行。脚本仅对指定进程使用 `-ma -e -x`；输出独立目录、EXE/PDB 快照、原始字节日志、可读 UTF-8 日志及 dump 的异常码/摘要，`--analyze` 追加本地符号调用栈。它返回 **ProcDump** 的退出码，不能当作被监控程序退出码；成功生成异常 dump 时也可能返回 1。监控超时返回 124 并保留输出，目标进程可能仍在运行。无异常、无 dump 不代表历史间歇问题已修复。脚本没有注册全局事后调试器。

打开指定 dump 并加载同一次构建的符号：

```powershell
$dev = Get-Content $env:PVZ_DEV_CONFIG -Raw -Encoding UTF8 | ConvertFrom-Json
& $dev.Tools.Cdb -z 'build/dumps/<本次目录>/<文件>.dmp' -y 'build/progress-diagnostics/RelWithDebInfo' -c '.ecxr; kv; q'
```

本机 WinDbg 新版下载端点返回 403，已改用微软签名 SDK 中的 x64 CDB/经典 WinDbg，解包到用户工具缓存，无需安装全套 SDK。受控 `__fastfail(7)` 已抓到 `0xC0000409`，CDB 能定位 `pvz_dump_probe!main`；这仅验证工具链，不是历史 `progress_test` 根因结论。

## Android 档案与 Ghidra 后续

2026-11-12 启动器自动更新核心到 Build 460.10；APK/OBB 不变，旧 460.9 样本保留。所有组合见 [参考版本表](../../docs/evidence/reference-builds.json)，不要按 APK 版本混合时间/地址证据。

原版启动器“存档管理 → 存档备份”需要应用的所有文件访问权限，已通过本实例正常授权页开启。备份路径为 `/storage/emulated/0/SHUTTLEBackup/pp.dat`；仅本地保存到 `build/reference-saves/`，保留指纹及来源，不提交私人原档/解码 JSON。现有样本是明文 RTON v1 PlayerInfo，已与独立解码比较一致，语义迁移仍待字段映射和更多进度样本。

原生客户端现在支持只读 `PvZ2SHUTTLE --audit-android-save <pp.dat>`，仅输出格式和对象类摘要，`migration_verified` 固定为 `false`。支持中文路径，不修改备份或桌面进度。RTON读取器与独立解码对2116文档及现有真实档全字段/类型比较一致，不能据此推定短字段含义或所有历史版本兼容。

原版活动档另在本实例的 `/sdcard/Android/data/com.ea.game.pvz2_shu/files/No_Backup/pp.dat`。只读采样应拉取两次并确认稳定，保留字节数、摘要、画面和实际输入；不修改该路径。2026-11-12教程拾币的前后副本只观察到c变化，仍需要重复样本和静态读写调用确认。

`playerinfo_fields.py` 是离线受限Ghidra文本提取器，必须同时验证原始基库与反编译文本指纹；字面量、条件流、未知写操作及重复声明有回归。它输出静态候选和原对象偏移，不能运行反编译C或把ARM64偏移用作桌面C++布局。元数据见 [字段证据](../../docs/evidence/android-playerinfo-fields.md)，测试为 `python -m unittest discover -s tools/dev -p 'test_*.py'`。

Ghidra 拒绝工程路径中以 `.` 开头的目录；请把工程放在 `D:/Temp/User/pvz-shuttle-apk-parity/active-cores/` 等非隐藏路径，原始输入/日志仍可在工作区。当前新核心工程导入已保存但分析超时，不能仅凭退出码 0 判完成。`tools/ghidra/DumpStarterFrameworks.java` 按完整符号名采集，未命中不代表类不存在，不会复用旧地址。
