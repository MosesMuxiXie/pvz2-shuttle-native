# PvZ 2 SHUTTLE 原版桌面移植

本项目将 **PvZ 2 SHUTTLE 26.10.1** 的原版游戏代码、main.460 OBB 和 460.11 更新核心接入桌面窗口、图形、音频和输入。

**下载安装**　Windows 10、11 用户下载对应架构的 `Setup-…-host-x64.exe` 或 `Setup-…-host-arm64.exe`，按向导选择原版 26.10.1 APK、460.9 OBB 和 460.11 更新核心。安装后从开始菜单启动。Apple Silicon 用户打开 `.pkg` 安装包，从「应用程序」启动游戏，首次打开时选择同一组原版文件。[下载原版 26.10.1 开发版安装程序](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.10.1-dev.6)

**Windows 安卓存档**　先关闭游戏，在开始菜单打开 **SHUTTLE Save Management**，选择“恢复存档”，打开安卓备份的 `pp.dat` 或 `ppshuttle.dat`。确认后会启动游戏并载入进度。上一次桌面进度保存在同目录的 `pp.before-import.dat`。选择“备份存档”可将当前进度导出为安卓格式。

**Mac 安卓存档**　在游戏的应用菜单打开「存档管理」，确认重启后选择「恢复存档」，选中安卓的 `pp.dat` 或 `ppshuttle.dat` 即可载入。也可以在同一菜单导出当前进度。

**桌面操作**　鼠标单击与拖动对应原版触摸。在战斗中，数字键 `1–8`（含小键盘）依次点击左侧固定卡槽，`S` 点击右下角铲子，空格点击鼠标所在位置。战斗画面右上角出现暂停按钮时，按 `P` 打开原版暂停菜单，再点击「继续」回到战斗。松开按键完成点击。用鼠标点击草坪种植，`Esc` 对应原版返回操作。文本框输入和协议表单使用各自的键盘操作。

| 目标 | 当前交付与验证 |
| --- | --- |
| Windows 10、11 x64 | 已构建安装包。在 Windows 11 x64 上实测安装、升级、协议、重启读档和战斗。Windows 10 x64 尚无运行记录。 |
| Windows 10、11 ARM64 | 已交叉构建安装包。宿主、启动器、协议 DLL 和图形 DLL 均已校验为 ARM64。仅做静态验证。 |
| macOS 14 及以上，Apple Silicon | 已在 macOS 15 ARM64 构建机器安装 `.pkg`。安装收据、应用签名、架构和安装内容均已校验。尚无实机游玩记录。 |
| macOS，Intel | AppKit 窗口和协议组件已编译为 x86_64。原版游戏库为 ARM64，Intel 版游戏代码翻译及调用接口仍在开发。 |

### 构建与测试

公开分支提供宿主源码、补丁、构建脚本和测试。构建时从本机提供相应版本的 APK、OBB 和更新核心。生成的完整安装包位于 `original-native/build/installer/`。

- [原版移植实现与实测记录](original-native/README.md)
- [Windows 安装器构建说明](original-native/installer/README.md)
- [macOS 构建与验证](original-native/macos/README.md)

Windows 安装版已进入教程和复兴时代第 2 夜，并实测图鉴、能力卡和点歌机。26.10 的在线关卡归档尚缺，全部世界、特殊模式和逐场景音画一致性仍待核验。

宿主沿用对应组件的许可证。Reflourished-Darwin 衍生代码使用 GPL-2.0-or-later，Windows x64 宿主链接使用 GPL-3.0 的 ScarletNX。仓库内保留各组件的版权声明和[许可证文本](original-native/licenses/)。原版游戏素材由构建者在本机提供。

### Reimagined 历史版本

旧项目保存在 [Reimagined 归档分支](https://github.com/MosesMuxiXie/pvz2-shuttle-native/tree/archive/reimagined-2026-12-10)。旧标签 `v26.10.1` 和此前发布的 Windows、macOS universal 下载属于 Reimagined。原版移植使用 `original-native-` 前缀的标签。
