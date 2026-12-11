# PvZ 2 SHUTTLE 原版桌面移植

[English](../README.md) · **简体中文** · [日本語](README.ja.md)

这个项目让你在桌面窗口中游玩安卓版 **PvZ 2 SHUTTLE 26.11.1**。移植版运行原版游戏代码，使用原版画面、音频和规则。桌面宿主负责窗口、图形、音频和输入，在 Windows x64 上会在本机翻译游戏的 ARM64 指令。

## 开始游玩

1. 从安卓安装中准备 **26.11.1 APK** 和 **460.9 OBB**（`main.460.com.ea.game.pvz2_shu.obb`）。宿主会直接读取 APK 内的 460.11 核心。[OBB 更新说明](../original-native/installer/README.md)
2. 从[开发版 11 下载页](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-dev.11)选择安装包。在 Windows 上运行以 `-host-x64.exe` 或 `-host-arm64.exe` 结尾的 Setup 安装程序，按向导选择两份文件，再从开始菜单启动。在 Apple Silicon Mac 上打开 `-macOS-arm64.pkg` 安装包，从「应用程序」启动游戏，首次打开时选择这两份文件。
3. 游戏显示原版协议时，按提示完成选择。想接着玩安卓进度，可以导入存档。

Windows 用户关闭游戏后，从开始菜单打开 **SHUTTLE Settings**，切换「高画质（下次启动）」。Mac 用户可在应用菜单切换「高画质（下次启动生效）」。取消勾选即可用普通画质启动一次，随后一次启动会像安卓版一样恢复默认高画质。

### 导入安卓存档

Windows 用户先关闭游戏，在开始菜单打开 **SHUTTLE Save Management**。Mac 用户在应用菜单打开「存档管理」，确认重启。选择「恢复存档」，打开安卓备份的 `pp.dat`、`ppshuttle.dat`，或包含 SHUTTLE 玩家存档的 `.bak` 文件。确认后游戏会启动并载入进度。上一次桌面进度保存在 `pp.before-import.dat`。选择「备份存档」可导出当前进度。

## 操作键位

| 输入 | 游戏操作 |
| --- | --- |
| 鼠标单击、拖动 | 对应安卓的点按和滑动。选卡后点击草坪即可种植。 |
| `1`–`8`（含小键盘） | 战斗中选择左侧对应的卡槽。 |
| `S` | 战斗中选择铲子。 |
| 空格 | 点击指针位置。选卡后把指针移到草坪格上即可种植。 |
| `P` | 暂停按钮可见时打开原版暂停菜单，点击「继续」回到战斗。 |
| `Esc` | 执行安卓返回操作。 |

松开快捷键完成点击。文本框和协议表单使用各自的键盘操作。

## 支持平台

| 平台 | 安装与验证情况 |
| --- | --- |
| Windows 10、11 x64 | Windows 11 x64 全新安装 26.11.1 后显示原版协议。安装版成功载入安卓存档并进入复兴时代第 2 夜战斗。Windows 10 尚无游玩记录。 |
| Windows 10、11 ARM64 | 26.11.1 安装包已构建。已校验宿主、启动器、协议和图形组件的 ARM64 架构，尚无游玩记录。 |
| macOS 14 及以上，Apple Silicon | 26.11.1 已在 macOS 15 ARM64 构建机安装，安装收据、文件、架构和应用签名均已核对。尚无游玩记录。应用使用 ad-hoc 签名，安装包未签名、未公证。 |
| Intel Mac | 开发中。窗口和协议组件可编译为 x86_64，运行 ARM64 游戏代码所需的翻译与调用后端尚待完成，目前没有安装包。 |

## 移植进度

| 版本 | 进展 |
| --- | --- |
| 开发版 4 | 26.10.1 版本使用与安卓版相同的 `CDN.26.10` 缓存目录。 |
| 开发版 5 | 在 Windows 11 x64 的复兴时代第 2 夜实测暂停、恢复、选卡、种植和铲除。 |
| 开发版 6 | 发布两个 Windows 安装包和一个 Apple Silicon 安装包。在 Windows 11 x64 实测导入安卓存档和用空格种植。 |
| 开发版 7 | 修正了与安卓版一致的高画质分辨率。重建并安装 x64 安装包，确认游戏启动并成功读档。重建了 ARM64 安装包和 Apple Silicon 安装包。 |
| 开发版 8 | 发布 Windows x64、Windows ARM64 和 Apple Silicon 安装器。Windows 11 x64 的游戏已查询 CDN.26.11 缓存。完整在线关卡内容待验证。 |
| 开发版 9 | 安装只需 APK 和 OBB。Windows 11 x64 卸载并重装后，原有进度、导入前备份和协议配置均保留，游戏可继续读档。 |
| 开发版 10 | Windows 和 Apple Silicon 可为下一次启动选择原版普通或高画质。 |
| 开发版 11 | 存档选择器支持安卓备份文件。在 Windows 11 x64 上，文件被占用时恢复会停止，当前存档和原有备份均已验证保留。 |

26.10.1 的 Windows 版已实测教程、复兴时代第 2 夜、图鉴、能力卡和点歌机。总地图的 1,248 个节点中，1,247 个可在 OBB 中匹配到关卡定义。完整在线关卡归档尚缺，全部世界、特殊模式和逐场景音画一致性仍待核验。

## 构建与项目历史

[原版移植实现与实测记录](../original-native/README.md) · [Windows 安装器构建说明](../original-native/installer/README.md) · [macOS 构建与验证](../original-native/macos/README.md)

构建者在本机提供原版游戏文件，安装包生成于 `original-native/build/installer/`。Reflourished-Darwin 衍生代码使用 GPL-2.0-or-later，Windows x64 宿主链接使用 GPL-3.0 的 ScarletNX。[组件许可证](../original-native/licenses/)

原版移植标签以 `original-native-` 开头。旧标签 `v26.10.1` 及其 Windows、macOS universal 下载属于 [Reimagined 历史版本](https://github.com/MosesMuxiXie/pvz2-shuttle-native/tree/archive/reimagined-2026-12-10)。
