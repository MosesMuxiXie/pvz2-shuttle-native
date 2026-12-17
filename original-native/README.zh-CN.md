# PvZ 2 SHUTTLE 26.11.1 原版桌面移植

[English](README.en.md) · **简体中文** · [日本語](README.ja.md)

内置版安装包已包含 26.11.1 APK 和 460.9 OBB。 [下载 26.11.1 t1 的全部安装包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1)

原作 [《植物大战僵尸 2》](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) 由 PopCap Games 开发、EA 发行 · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) 制作者为李子、华人天下游和明非的小樱花（CZ）· [桌面移植与各组件作者](CREDITS.md)

> t1 为正式版。Windows x64 和 Intel Mac 包含经过签名校验的预编译代码，可免去首次启动时完整翻译游戏代码。Windows ARM64 和 Apple Silicon 原生运行。Windows 离线游玩、完整关卡结算和重启读档已实机确认。其他平台通过安装与启动日志验收，不代表完成了关卡实玩测试。

![古埃及第 5 天实战，第一行已种下向日葵](screenshots/egypt-day-5.jpg)

## 下载安装包

| 你的电脑 | 标准版 | 完整离线版 |
| --- | --- | --- |
| Windows 10 / 11 · Intel 或 AMD x64 | [Windows x64 标准版](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) | [Windows x64 完整离线版](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe) |
| Windows 10 / 11 · ARM64，例如骁龙 | [Windows ARM64 标准版](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) | [Windows ARM64 完整离线版](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe) |
| Apple M 系列芯片的 Mac · macOS 14 或更高版本 | [在 t1 Release 页面选择 Apple Silicon 标准 `.pkg`](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) | [在 t1 Release 页面下载 Apple Silicon 完整离线包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) |
| Intel 处理器的 Mac · macOS 15 或更高版本 | [在 t1 Release 页面选择 Intel 标准 `.pkg`](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) | [在 t1 Release 页面下载 Intel 完整离线包及全部分卷](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) |

Windows 用户可在「设置 → 系统 → 关于」查看「系统类型」。Mac 用户可在「 → 关于本机」查看芯片或处理器。

Windows 完整离线包的 `.exe` 与所有编号 `.bin` 分卷必须下载到同一目录，并可按对应的 `SHA256SUMS-Windows-x64.txt` 或 `SHA256SUMS-Windows-arm64.txt` 校验。Mac 完整离线包如包含分卷，请一并下载同名 `.dmg` 和全部 `.dmgpart`，并按对应架构附件中的 `SHA256SUMS-macOS-arm64.txt` 或 `SHA256SUMS-macOS-x86_64.txt` 校验。标准版需要你提供原始 APK 和 OBB，标准安装包摘要也列在签名更新清单中。

## 硬件与磁盘空间

| 系统与 64 位处理器 | 图形接口 | 建议内存 | 下载前建议预留磁盘空间 |
| --- | --- | ---: | ---: |
| Windows 10 / 11 · Intel 或 AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10 / 11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14 及以上 · Apple M 系列 | Metal | 8 GB | 6 GB |
| macOS 15 及以上 · Intel x86_64 | Metal，无法创建显示时尝试 OpenGL | 16 GB | 10 GB |

请选择与处理器架构匹配的安装包，显卡和驱动需支持表中的图形接口。没有 32 位版本。内存和磁盘空间按首次安装估算，最低内存和显存尚未实测确定。

- 内置安装包约 2.2 GB，安装后的 APK 和 OBB 合计约 2.15 GB。表中已计入这两部分、程序、临时文件和缓存。标准版会保留所选原文件，并另存一份游戏数据。
- Windows x64 和 Intel Mac 使用包内签名预编译代码，首次启动无需完整翻译游戏代码。Intel Mac 仍需为系统临时文件和交换空间留出余量。Windows ARM64 和 Apple Silicon 直接运行游戏代码。

## 安装与启动

安装完成后，从 Windows「开始」菜单或 Mac「应用程序」打开 **PvZ 2 SHUTTLE**。在启动器选择画质和帧率，再点「开始游戏」。启动器也提供存档管理、官方公告和 GitHub 更新检查。

Windows x64 和 Intel Mac 使用已校验的预编译代码启动，不需在首次启动时完整转换游戏代码。Apple Silicon 和 Windows ARM64 直接运行原生游戏代码。

如果 Windows 缺少兼容的 WebView2 Runtime，安装程序会自动从微软下载并安装。下方视频演示标准安装流程。

使用 Mac 标准包时，直接选择解压后的 26.11.1 APK 和 main.460 OBB。r8 按 SHA-256 识别版本，在本机将 460.1 和 460.2 的副本更新到 460.9。上表的内置包无需选文件。

<details>
<summary>观看首次安装教程 · 1 分钟</summary>

![观看首次安装教程 · 1 分钟](guides/install.zh-CN.webp)

[下载 MP4](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.zh-CN.mp4) · Windows 安装从 0:15 开始，Mac 从 0:38 开始。

</details>

程序从你选择的 APK 读取安卓图标。Windows 的开始菜单和游戏窗口会显示该图标。Mac 在游戏运行时的程序坞，以及 `~/Applications` 下的启动替身上显示它。

Mac 应用采用临时签名。安装包未经开发者签名和 Apple 公证。

## 启动失败时查看日志

r8 会把启动阶段、系统架构、错误和运行输出写到本机。遇到问题请先保留 `shuttle-startup.log`。如果已经重试过一次，查看同目录的 `shuttle-startup.previous.log`。

Windows x64 完整关卡流程、结算和重启读档已确认通过。Windows ARM64 与两种 Mac 架构完成了发行包安装、启动和详细日志检查。本轮没有安排 8 GB 设备测试，也没有降低公开硬件建议。

| 平台 | 日志目录 |
| --- | --- |
| Windows x64 / ARM64 | 游戏安装目录，默认是 `%LOCALAPPDATA%\Programs\PvZ2SHUTTLE-OriginalNative`。自定义安装时打开 `ShuttleNative.exe` 所在目录。 |
| Intel Mac / Apple 芯片 Mac | 在访达按 `⌘⇧G`，输入 `~/Library/Logs/PvZ2SHUTTLE-OriginalNative/`。报错时也可点「显示日志」。 |

Windows 点击「开始游戏」后生成日志。如果旧日志被占用，查看 `shuttle-startup.fallback.log`。日志不会自动上传，分享前请检查用户名、文件路径和其他个人信息。

## 接着玩安卓存档

Windows 用户先退出游戏，再从开始菜单打开 **SHUTTLE Save Management**。Mac 用户在游戏菜单选择「存档管理」，确认重启。

点击「恢复存档」，选择 `pp.dat`、`ppshuttle.dat` 或 `pp.dat.bak`。游戏会载入这份进度，原有桌面存档会备份为 `pp.before-import.dat`。要导出当前进度，点击「备份存档」。

## 操作

- 鼠标点击对应点按，拖动对应滑动。
- **Mac 全屏** — 在菜单栏选择「窗口 → 进入全屏」，或按 `Control-Command-F`。游戏会铺满屏幕，鼠标位置仍映射到游戏画面。

| 按键 | 操作 |
| --- | --- |
| `1` `2` `3` `4` | 从上到下选择第 1–4 个卡槽 |
| `Q` `W` `E` `R` | 从上到下选择第 5–8 个卡槽 |
| `A` | 战斗中一键收集可拾取的阳光、金币、宝石、叶绿素和幼苗（t1 新增） |
| `F` | 选择叶绿素 |
| `D` | 选择铲子 |
| `V` | 切换加速 |
| `Space` | 打开暂停菜单 |
| `Enter` | 点击鼠标所在位置 |
| `Esc` | 安卓返回键 |

每按一次 A 收集一批，暂停和文字输入时无效。其余键位从 r8 起生效。小键盘 `1–8` 也可以选卡。选卡和工具快捷键点击固定位置，请在对应按钮可见时使用。暂停后点菜单里的「继续」恢复战斗。

要用普通画质启动一次，可在 Windows 的 **SHUTTLE Settings** 或 Mac 游戏菜单中取消勾选「高画质（下次启动）」。

## Windows 11 x64 实测

从安卓备份恢复后，我们进入古埃及第 5 天并种下向日葵。重启后仍可进入同一关，金币为 5,690。Windows ARM64 已校验程序架构，两种 Mac 安装包均已测试安装。Windows 10、Windows ARM64 和 Mac 的实际游玩仍待验证。

![古埃及地图，已解锁第 5 天](screenshots/egypt-map.jpg)

[构建与实测记录](README.md) · [组件许可](licenses/)
