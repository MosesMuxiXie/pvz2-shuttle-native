# PvZ 2 SHUTTLE 26.11.1 t3 原版桌面移植

[English](../README.md) · **简体中文** · [日本語](README.ja.md)

**[下载 t3](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t3)** · 已有 26.11.1 APK 和 460.9 OBB 可选标准版。首次安装可选完整离线版，内含这两个文件。

Windows x64 和 Intel Mac 首次启动会校验并加载安装包内的预编译代码，无需在本机重新翻译游戏代码。Windows ARM64 和 Apple Silicon 直接运行原生代码。战斗中按 `A` 可一键收集。

**t3 更新** 修复了 Windows x64 和 Intel Mac 已知的商店闪退。内存紧张时，可在启动器勾选「低内存模式」，以标准画质和 30 FPS 运行，减小纹理解码缓冲。取消勾选后仍可使用原有设置。

**服务端阻塞** 测试时，26.11 配置和关卡请求跳转到网页，主资源包返回 HTTP 500。t3 会拒收错误内容并保留有效缓存。已有离线内容可玩，首次下载和联网活动仍取决于服务端恢复。完整离线版包含 APK 和 OBB，无法代替线上活动资源。

原作 [《植物大战僵尸 2》](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) 由 PopCap Games 开发、EA 发行 · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) 制作者为李子、华人天下游和明非的小樱花（CZ）· [桌面移植与各组件作者](../original-native/CREDITS.md)

![古埃及第 5 天实战，第一行已种下向日葵](../original-native/screenshots/egypt-day-5.jpg)

## 下载安装包

| 你的电脑 | 标准版 | 完整离线版 |
| --- | --- | --- |
| Windows 10 / 11 · Intel 或 AMD x64 | [.exe · 401.4 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-2.bin) · 2.48 GB |
| Windows 10 / 11 · ARM64（如骁龙） | [.exe · 297.2 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-2.bin) · 2.38 GB |
| Apple M 系列芯片的 Mac · macOS 14 或更高版本 | [.pkg · 12.4 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) | [.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg) · 2.09 GB |
| Intel Mac · macOS 15 或更高版本 | [.pkg · 102.7 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) | [.dmg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.dmg) + [.002.dmgpart](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.002.dmgpart) · 2.18 GB |

**只选对应架构的一种版本。** Windows 完整离线版要把 `.exe` 和 **2 个 `.bin`** 下载到同一文件夹，保留原文件名，再运行 `.exe`。Apple Silicon 版直接打开 `.pkg`。Intel Mac 版请将 `.dmg` 和 `.002.dmgpart` 放在一起，打开 `.dmg`，运行其中的安装包。[查看 SHA-256 校验表](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/SHA256SUMS.txt)。

从 t1 或 t2 更新前请先备份存档并退出游戏，在启动器中检查更新。也可以按上表手动安装。

**从 r9 或 r9.2 升级时**，建议先备份存档，退出游戏后手动安装 t3。Windows 选择原安装目录可复用校验通过的游戏文件。旧启动器可能无法识别新的 `t3` 标签。

Windows 用户可在「设置 → 系统 → 关于」查看「系统类型」。Mac 用户可在「 → 关于本机」查看芯片或处理器。

## 硬件与磁盘空间

| 系统与 64 位处理器 | 图形接口 | 建议内存 | 下载前建议预留磁盘空间 |
| --- | --- | ---: | ---: |
| Windows 10 / 11 · Intel 或 AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10 / 11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14 及以上 · Apple M 系列 | Metal | 8 GB | 6 GB |
| macOS 15 及以上 · Intel x86_64 | Metal，无法创建显示时尝试 OpenGL | 16 GB | 10 GB |

请选择与处理器架构匹配的安装包，显卡和驱动需支持表中的图形接口。没有 32 位版本。内存和磁盘空间按首次安装估算，最低内存和显存尚未实测确定。

- 安装后的 APK 和 OBB 约占 2.15 GB。请另留安装包、应用和临时文件所需空间。标准版会复制所选文件，保留原件。
- Intel Mac 还需在系统盘为临时文件和交换空间预留余量。

## 安装与启动

安装完成后，从 Windows「开始」菜单或 Mac「应用程序」打开 **PvZ 2 SHUTTLE**。在启动器选择画质和帧率，再点「开始游戏」。启动器也提供存档管理、官方公告和 GitHub 更新检查。

Windows 两种版本都内置 WebView2 安装程序，缺少兼容版本时会自动安装。下方视频演示标准安装流程。

全新安装标准版时，请选择 26.11.1 APK 和 main.460 OBB。安装程序会校验这两个文件，可将 460.1 或 460.2 的副本在本机升级到 460.9。

<details>
<summary>观看首次安装教程 · 1 分钟</summary>

![观看首次安装教程 · 1 分钟](../original-native/guides/install.zh-CN.webp)

[下载 MP4](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.zh-CN.mp4) · Windows 安装从 0:15 开始，Mac 从 0:38 开始。

</details>

程序从你选择的 APK 读取安卓图标。Windows 的开始菜单和游戏窗口会显示该图标。Mac 在游戏运行时的程序坞，以及 `~/Applications` 下的启动替身上显示它。

Mac 应用采用临时签名。安装包未经开发者签名和 Apple 公证。

## 战斗快捷键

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

## 启动失败时查看日志

游戏会在本地滚动记录运行、内存和网络状态。发生闪退时，先保留 `shuttle-startup.log`、`shuttle-runtime.log`、`shuttle-memory.log`、`shuttle-network.log` 和 `shuttle-last-session.json`，如有 `shuttle-crash.log` 也请保留。重试后可查看 `shuttle-startup.previous.log`。

可在启动器的「版本更新」中点击「查看诊断日志」或「导出诊断摘要」。在 Windows 排查更新问题时，也请查看 `shuttle-launcher.log`。

| 平台 | 日志目录 |
| --- | --- |
| Windows x64 / ARM64 | `%LOCALAPPDATA%\PvZ2SHUTTLE\OriginalNative` |
| Intel Mac / Apple 芯片 Mac | 在访达按 `⌘⇧G`，输入 `~/Library/Logs/PvZ2SHUTTLE-OriginalNative/`。报错时也可点「显示日志」。 |

Windows 点击「开始游戏」后生成日志。如果旧日志被占用，查看 `shuttle-startup.fallback.log`。日志不会自动上传，分享前请检查用户名、文件路径和其他个人信息。

## 接着玩安卓存档

Windows 用户先退出游戏，再从开始菜单打开 **SHUTTLE Save Management**。Mac 用户在游戏菜单选择「存档管理」，确认重启。

点击「恢复存档」，选择 `pp.dat`、`ppshuttle.dat` 或 `pp.dat.bak`。游戏会载入这份进度，原有桌面存档会备份为 `pp.before-import.dat`。要导出当前进度，点击「备份存档」。

## Windows 11 x64 实测

Windows 11 x64 实测了商店分类与商品预览、首关结算、重启读档、安卓存档导入和僵王战。Windows ARM64 和两种 Mac 的安装与启动由 GitHub Actions 验证。未在 8 GB 设备上单独验收。 [查看 t3 验收记录](../original-native/RELEASE-t3.zh-CN.md)

<details>
<summary>古埃及地图，已解锁第 5 天</summary>

![古埃及地图，已解锁第 5 天](../original-native/screenshots/egypt-map.jpg)

</details>

[玩家指南](../original-native/README.zh-CN.md) · [构建与实测记录](../original-native/README.md) · [组件许可](../original-native/licenses/)
