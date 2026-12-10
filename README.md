# PvZ 2 SHUTTLE 原版桌面移植

本项目将 **PvZ 2 SHUTTLE 26.10.1** 的原版游戏代码、main.460 OBB 和 460.11 更新核心接入桌面窗口、图形、音频和输入。Windows 版通过安装程序安装，从开始菜单启动。Apple Silicon 开发版以包含 `.app` 的 ZIP 交付。

**获取原版移植源码**　使用本机的原版游戏文件可以从开发快照构建完整安装包。GitHub Releases 中标为 Latest 的 `v26.10.1` 属于 Reimagined 历史版本。[原版 26.10.1 开发快照 2](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.10.1-dev.2)

| 目标 | 当前交付与验证 |
| --- | --- |
| Windows 10、11 x64 | 已构建安装包。在 Windows 11 x64 上实测安装、升级、协议、重启读档和战斗。Windows 10 x64 尚无运行记录。 |
| Windows 10、11 ARM64 | 已交叉构建安装包。宿主、启动器、协议 DLL 和图形 DLL 均已校验为 ARM64。仅做静态验证。 |
| macOS 14 及以上，Apple Silicon | 已交叉构建开发版应用包。已校验 Mach-O 架构、签名代码页和归档完整性。仅做静态验证。 |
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
