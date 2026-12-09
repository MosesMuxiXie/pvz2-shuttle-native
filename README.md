# PvZ Shuttle Reimagined

PvZ Shuttle Reimagined 是非官方 Windows 单机策略项目。当前主线是 `native/` 中的 C++20 / SDL3 客户端。它以 SHUTTLE 26.11.1 的数据包 460.9 为对照，提供重新设计的界面、原创插画和独立玩法。项目与 PopCap、Electronic Arts 和 SHUTTLE 制作组无隶属关系。

## 下载与安装

**0.3.0-rc.1 是 Windows x64 发布候选包**，面向最终验收。安装包和便携包的文件名带有 `0.3.0-rc.1`，游戏内版本为 `0.3.0`。验收范围、已知问题和迁移步骤见 [候选版说明](release_notes.md)。

0.2.2 Windows 预览版可从 [GitHub 发行页](https://github.com/MosesMuxiXie/pvz2-shuttle-reimagined/releases/tag/v0.2.2) 下载。

| 文件 | 使用方式 |
| --- | --- |
| `PvZ2SHUTTLE-Reimagined-Setup-0.2.2-win64.exe` | 按用户安装，通过开始菜单启动。 |
| `PvZ2SHUTTLE-Reimagined-0.2.2-win64.zip` | 将整个压缩包解压到同一目录，运行 `PvZ2SHUTTLE.exe`。 |
| `SHA256SUMS.txt` | 核对下载文件的 SHA-256。 |

两个包都可离线启动。随包提供原创插画、30 首配乐与结算短曲、21 个音效、运行数据和 Noto Sans CJK SC 字体。可通过 `PVZ_ASSET_ROOT` 接入带有 `ui/font_zh.ttc` 的本地素材树。普通存档位于 `%APPDATA%\LocalGames\ShuttlePC\progress.json`，卸载程序保留该目录。

```powershell
Get-FileHash .\PvZ2SHUTTLE-Reimagined-Setup-0.2.2-win64.exe -Algorithm SHA256
```

早期 Python 版本及其 macOS 构建说明见 [历史发行页](https://github.com/MosesMuxiXie/pvz2-shuttle-reimagined/releases/tag/v26.10.1)。

## 预览版内容

- 26 个世界和 1,809 条关卡目录。世界选择、路线式选关和选卡接入同一游戏流程。
- 战斗、首领阶段、传送带、潮汐和矿车，以及三消、敲击、折线弹廊等独立玩法。
- 图鉴、商店、花园、成就、每日挑战、设置和本地进度。
- 新增原创埃及战场和战斗道具美术，修正墓碑、矿车轨道、连续弹道碰撞和格物波次事件。

玩法和开场资源、波次时序、射击间隔、个别伤害数值仍有差异。[发行说明](release_notes.md) · [战斗与难度审计](docs/reviews/2026-12-04-combat-balance.md) · [更新记录](CHANGELOG.md)

## 导入安卓存档

可选导入工具读取 Android `ppshuttle.dat`，将可识别的植物、等级、种子包和货币写入单独的新文件，并输出逐项审计。工具需要 Python 3.10+ 和单独取得的 pyvz2 RTON 解码器。从解压目录运行以下命令，用实际路径替换示例中的目录。

```powershell
python tools/import_android_save.py 'D:\Android export\ppshuttle.dat' --decoder-dir 'D:\pyvz2\OBBEdit\libraries' --output '.\android-progress.json' > '.\android-audit.json'
.\PvZ2SHUTTLE.exe --audit-save .\android-progress.json
.\PvZ2SHUTTLE.exe --game --content content --progress .\android-progress.json
```

Android 地图事件缺少足以判断通关与星级的对应字段。已导入的植物、等级、种子包和货币可用于新 PC 档。PC 预览版沿用版本 1 存档。升级验收时先备份原档，使用 `--progress <副本路径>` 测试候选版，再核对通关、星星、货币和设置。

## 从源码构建

需要 Visual Studio 2022 的 C++ 桌面工具集、Windows SDK、CMake 和 PowerShell 7。封装安装程序时还需要 Inno Setup 6。

```powershell
pwsh -File tools/build_native.ps1
pwsh -File tools/package_windows_release.ps1 -BuildDirectory build/native-desktop -Candidate rc.1
```

`build_native.ps1` 用于开发构建。开发时可通过 `PVZ_ASSET_ROOT` 指定本机素材树。Windows 发布脚本使用构建目录中的 Release 产物，下载固定版本的发行字体，并在工作区的 `dist` 下生成安装包、便携包和校验文件。

| 命令 | 用途 |
| --- | --- |
| `PvZ2SHUTTLE.exe --version` | 检查客户端版本和参考数据版本。 |
| `PvZ2SHUTTLE.exe --game --content content` | 启动游戏。 |
| `PvZ2SHUTTLE.exe --run-level content egypt_2 --seconds 30` | 以固定步长运行关卡并输出回放数据。 |

[原生开发说明](native/README.md) · [许可证与鸣谢](NOTICE.md)
