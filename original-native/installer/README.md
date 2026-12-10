# SHUTTLE 原生版 Windows x64 和 ARM64 开发安装包

## Windows ARM64

目标为 Windows 10、11 ARM64。准备固定上游、zlib 和 ASTC 源码后运行 `bash build-window-arm64.sh`；默认交叉工具链为 `build/win-arm64/llvm-mingw-20261020-ucrt-x86_64`。在 PowerShell 中运行：

```powershell
./consent-ui/build.ps1 -Architecture arm64 -OutputDirectory build/win-arm64/consent
python -m installer.build_installer <apk> <obb> --arch arm64
```

将同版 ANGLE 的 `angle-arm64-2026-11-08.zip` 及微软 158.0.4370.61 的 `MicrosoftEdgeWebView2RuntimeInstallerARM64.exe` 放在 `build/installer-deps`。离线运行时的 SHA-256 为 `631ed85e0ef396812afb4e3f02bf9513ae50b483c1584a2c7ace0cd4230799ff`。安装器核验五个 PE 文件的架构，以及它们的非系统依赖，并附带交叉工具链的运行库许可。

## Windows x64

这是 26.10.1 的本地联调安装器。它安装独立窗口宿主、原版同意表单组件、匹配的 APK 和 OBB、ANGLE D3D11 图形库及 MSYS2 运行时。此版本加入 ASTC 软件解码，修复了此前加载后的主菜单黑屏。Windows 开发构建已显示原版同意表单和主菜单。独立 QA 宿主使用同源 ANGLE 库，已验证重启读档、教程前 3 天通关和第 4 天失败结算。后期世界、特殊模式和画面对照仍待验收。

安装包还会在 `shuttle.apk` 同目录放置 `shuttle-core-460.11.so`，供 Windows 宿主加载。默认来源为 `build/shuttle-core-460.11.so`，也可用 `--core` 指定本地的 `libczProject_official.so`。安装器要求 SHA-256 为 `0083d72b1fde41f284a5c42ef3a86ac2c5f1f6820d544df5f340729de05b0c19`。该 460.11 候选已在 Windows QA 宿主实测进入 Night 2 战斗。Android 参考实例外部应用文件目录内的更新核心具有相同 SHA-256，APK 和 OBB 也分别匹配。在线配置请求曾返回 403 或重定向到 HTML 首页，归档请求也返回过 500。完整内容一致性仍待验收。此前使用 451.0 核心时，QA 宿主在后期关载入阶段崩溃。

## 构建安装器

先从 `original-native` 执行 `build-probe.sh` 和 `build-window.sh`，再用 PowerShell 执行 `consent-ui/build.ps1` 生成 x64 同意表单 DLL。`build-window.sh` 会构建并静态链接 texture2ddecoder 1.0.6 的 ASTC 解码器。安装器在 `licenses` 目录附带解码器和所用头文件的许可声明。需要 Python 3.11 或更高版本及 Inno Setup 6.3 或更高版本。本机使用 Inno Setup 6.7.3 构建。把下列文件放入 `build/installer-deps`。

- `angle-x64-2026-11-08.zip`，来自 [mmozeiko/build-angle 的 Windows x64 发布](https://github.com/mmozeiko/build-angle/releases/tag/2026-11-08)。
- `LICENSE-ANGLE.txt`，保存 [该 ANGLE 提交的原始 LICENSE 文件](https://raw.githubusercontent.com/google/angle/97d96dab705cf5b856885d42d736e2cd1881a63e/LICENSE) 的字节内容。
- `MicrosoftEdgeWebView2RuntimeInstallerX64.exe`，使用 2026 年 12 月 3 日的 [Microsoft WebView2 Evergreen x64 离线安装程序](https://msedge.sf.dl.delivery.mp.microsoft.com/filestreamingservice/files/c9f98371-ad68-4ab8-b2d1-35c992a924bd/MicrosoftEdgeWebView2RuntimeInstallerX64.exe)。

从 `original-native` 运行。路径按本机文件位置填写。

```powershell
python -m installer.build_installer 'D:\path\PvZ 2 SHUTTLE v26.10.1.apk' 'D:\path\main.460.com.ea.game.pvz2_shu.obb'
```

脚本校验 APK、APK 内 ARM64 游戏库、OBB、460.11 核心候选、ANGLE 包和许可证以及 WebView2 离线安装程序的 SHA-256，并递归检查 x64 DLL 导入。APK 与 OBB 的既有校验保持启用。默认核心路径为所选构建目录下的 `shuttle-core-460.11.so`。`--build` 可指定宿主的输出目录。`--core` 可指定核心来源文件。`--clang64` 可指定包含 `bin` 和 `share/licenses` 的 MSYS2 CLANG64 目录。`--consent-dll` 可选择已构建的 x64 同意表单 DLL。`--iscc` 可指定 `ISCC.exe`。输出位于所选构建目录的 `installer/PvZ2SHUTTLE-OriginalNative-Setup-26.10.1-dev-x64.exe`。

测试命令如下。

```powershell
python -m unittest -v test_inputs installer.test_installer
```

## 安装、启动和卸载

安装器面向 Windows 10 和 11 x64，以当前用户权限安装。默认目录为 `%LOCALAPPDATA%\Programs\PvZ2SHUTTLE-OriginalNative`，也可选择有写入权限的目录。本机缺少兼容的 WebView2 时，安装器会运行内置的离线运行时安装程序。开始菜单中使用 **PvZ 2 SHUTTLE Original Native (Development)** 启动，日志保存在安装目录的 `shuttle-startup.log`。首次启动需要翻译游戏代码，耗时取决于电脑性能。

通过开始菜单的卸载入口或 Windows 的已安装应用卸载。卸载会移除 APK、OBB、程序文件、快捷方式、启动日志、翻译缓存以及该安装的 WebView2 配置缓存。生成的游戏配置和存档留在安装目录下的 `game-data`，重装时选择同一目录即可复用。系统共用的 WebView2 Runtime 由 Microsoft 管理。

## 从安卓版恢复游戏进度

安卓版 26.10.1 启动器的「存档管理」将游戏中的 `No_Backup/pp.dat` 备份为共享存储根目录下的 `SHUTTLEBackup/pp.dat`。Windows 开发快照 2 可以读取相同的玩家存档。

1. 在 Windows 版中完成首次启动和协议流程，然后关闭游戏。
2. 在安装目录中打开 `game-data\sdcard\Android\data\com.ea.game.pvz2_shu\files\No_Backup`。将当前的 `pp.dat` 复制到另一个文件夹，以便恢复桌面版原有进度。
3. 将安卓玩家存档的**副本**放到 `No_Backup` 目录，命名为 `pp.dat` 并替换同名文件。安卓备份名为 `ppshuttle.dat` 时也使用此目标文件名。
4. 从开始菜单启动游戏，点击标题画面的开始按钮即可读取进度。要恢复先前的桌面进度，请先关闭游戏，再把第 2 步保留的文件复制回原处。

Windows x64 隔离测试使用已有教程进度的游戏数据，仅替换 `pp.dat` 后进入了安卓存档的世界地图。游戏写回存档后，另一次启动仍读取了该存档的关卡记录。
