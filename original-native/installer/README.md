# SHUTTLE 原版 Windows 安装包

## 安装和启动

1. 为 Windows 10 或 11 选择 x64 或 ARM64 安装包。
2. 内置版会自动安装 APK 和 OBB。使用标准版时，在安装向导选择原版 26.11.1 APK、`main.460.com.ea.game.pvz2_shu.obb`，460.11 核心已包含在 APK 中。安装器校验每个文件的 SHA-256，再复制到安装目录。升级时选择同一个安装目录，可留空以复用原版文件。
3. 从开始菜单打开 **PvZ 2 SHUTTLE Original Native**，在启动器选择画质和帧率上限，再点「开始游戏」。启动器也提供存档管理、官方公告和 GitHub 更新检查。t1 x64 AOT 版直接加载签名预编译代码，缺少组件或校验失败时会阻止启动并提示修复。开发构建可能在首次启动时翻译代码并等待数分钟。Windows 诊断日志位于 `%LOCALAPPDATA%\PvZ2SHUTTLE\OriginalNative\shuttle-startup.log`。

两种 Windows 版本均需 64 位处理器和支持 Direct3D 11 的图形驱动。下载前建议 x64 预留 8 GB 磁盘空间、配备 16 GB 内存，ARM64 预留 6 GB 磁盘空间、配备 8 GB 内存。详见[空间估算](../README.zh-CN.md#硬件与磁盘空间)和[战斗快捷键](../README.zh-CN.md#操作)。

默认安装目录是 `%LOCALAPPDATA%\Programs\PvZ2SHUTTLE-OriginalNative`。安装器以当前用户权限运行。t1 标准版和完整离线版均附带 WebView2 Runtime 安装程序，缺少兼容版本时自动安装。完整离线版请将同一架构的 `.exe`、`-1.bin` 和 `-2.bin` 放在同一目录，保留文件名，再运行 `.exe`。

从开始菜单或 Windows「已安装的应用」卸载。卸载会移除程序、安装器复制的原版文件和运行缓存。游戏配置和存档留在安装目录的 `game-data` 下。重装时选择同一目录即可复用。

### 启动诊断

Windows x64 和 ARM64 都把日志写入 `%LOCALAPPDATA%\PvZ2SHUTTLE\OriginalNative\`。启动下一次游戏时，原日志保留为 `shuttle-startup.previous.log`。文件被占用时查看 `shuttle-startup.fallback.log`。分享前请检查路径和其他个人信息。

### 如果安装器提示 main.460 OBB 版本不匹配

t1 标准版可直接选择解压的 460.1、460.2 或 460.9。前两版长度相同，文件名也可能相同。安装器按 SHA-256 匹配，在临时目录分块更新副本，校验为 460.9 后再安装。完整离线版已含 460.9。升级前请备份存档。

2026 年 12 月 13 日对照 [SHUTTLE 官方更新清单](https://down.pvz2shuttle.cn/manifest.json) 与三份完整文件。官网列出 MD5，桌面版使用下表实测的 SHA-256。

| 版本 | 字节数 | 官方 MD5 | SHA-256 |
| --- | ---: | --- | --- |
| 460.1 | 2,095,579,136 | `be21c6f0fe29ff243aaeaad2ca551833` | `b0173af535fd0b596f2b928ff43f755482cc2b1498136d12c20f5405cf28f371` |
| 460.2 | 2,095,579,136 | `7a219bb7fbfd54b4176aa33e48704b48` | `9fe5fa4a03b4657e49ffe6f58f7b72c19d9f08c1c2259728b13e02fd16945795` |
| 460.9 | 2,096,463,872 | `2963d0781e4715522cb12bc2d3bb9f8e` | `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be` |

标准包用已验证的 460.9 生成六段共 14,286,848 字节的更新数据。两个旧版分别在本机转换后，整份文件都匹配 460.9 的 SHA-256。使用其他版本、压缩包或损坏文件时请重新选择。

已有 460.1 备份和两份官方增量补丁时，也可在电脑上准备文件。将备份、两个补丁与脚本放在同一目录，用 Python 执行下列命令。输出路径请选择新文件名，以保留备份。[下载补丁工具的固定版本](https://raw.githubusercontent.com/MosesMuxiXie/pvz2-shuttle-native/443b45043149a0b45ba356319a8216dc181f483c/tools/rsbpatch.py)

```powershell
python rsbpatch.py chain --src main.460.com.ea.game.pvz2_shu.obb --patch 460.1_460.2.rsbpatch --patch 460.2_460.9.rsbpatch --out shuttle-460.9.obb
Get-FileHash .\shuttle-460.9.obb -Algorithm SHA256
```

本机按上述顺序生成的文件 SHA-256 为 `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be`。在安装向导中选择这个输出文件即可。

## 备份和恢复存档

关闭游戏后，从开始菜单打开 **SHUTTLE Save Management**。中文版窗口显示「存档管理」。

- **备份存档**将桌面存档导出到所选路径。安卓版的默认备份路径是共享存储根目录的 `SHUTTLEBackup/pp.dat`。
- **恢复存档**读取从 Android 导出的 `pp.dat`、`ppshuttle.dat` 或 `pp.dat.bak`，检查格式后写入游戏使用的 `No_Backup/pp.dat` 并启动游戏。已有桌面进度会先保存在同一目录的 `pp.before-import.dat`。

构建标准版前将已校验的 460.9 放到 `build/release-inputs/main.460.com.ea.game.pvz2_shu.obb`，或用 `--upgrade-obb <路径>` 指定。

## 构建 Windows x64

从 `original-native` 在 MSYS2 CLANG64 中运行 `build-probe.sh` 和 `build-window.sh`。再用 PowerShell 运行下列命令生成原版协议表单组件和安装包。

```powershell
./consent-ui/build.ps1
python -m installer.build_installer --host-only --arch x64 --aot-manifest path/to/manifest.json --aot-host path/to/shuttle-window.exe
```

## 构建 Windows ARM64

从 `original-native` 运行 `build-window-arm64.sh`。交叉工具链默认位于 `build/win-arm64/llvm-mingw-20261020-ucrt-x86_64`。在 PowerShell 中构建同架构的协议组件和安装包。

```powershell
./consent-ui/build.ps1 -Architecture arm64 -OutputDirectory build/win-arm64/consent
python -m installer.build_installer --host-only --arch arm64
```

构建需要 Python 3.11 或更高版本和 Inno Setup 6.7.3。安装器将图形库、协议组件、离线 WebView2 Runtime 及其许可证一起打包。打包脚本校验宿主、启动器、协议 DLL、图形 DLL 的架构和非系统依赖。将以下文件放到 `build/installer-deps`。

- `angle-x64-2026-11-08.zip` 或 `angle-arm64-2026-11-08.zip`，来自 [mmozeiko/build-angle 的发布页](https://github.com/mmozeiko/build-angle/releases/tag/2026-11-08)。
- `LICENSE-ANGLE.txt`，保存 [对应 ANGLE 提交的原始 LICENSE 文件](https://raw.githubusercontent.com/google/angle/97d96dab705cf5b856885d42d736e2cd1881a63e/LICENSE)。
- `MicrosoftEdgeWebView2RuntimeInstallerX64.exe` 或 `MicrosoftEdgeWebView2RuntimeInstallerARM64.exe`，版本 158.0.4370.61。文件名、字节数和哈希见 [打包脚本](build_installer.py)。

公开安装包输出到 `build/installer/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-<架构>.exe`。自动化部署可传入 `/SHUTTLEAPK="路径"` 和 `/SHUTTLEOBB="路径"`。

制作 t1 完整离线版时，使用 `--offline --bundle-webview2 --split`，并以固定版本 APK 和 OBB 作为位置参数。分卷输出目录为 `build/installer/volumes-<架构>`，内有安装程序、数据分卷和 SHA-256 校验表。x64 还需要下方的签名 AOT 参数。

```powershell
python -m installer.build_installer --offline --bundle-webview2 --split --arch arm64 shuttle.apk main.460.com.ea.game.pvz2_shu.obb
```

`--release-tag` 可指定对应的 GitHub 正式标签。完整离线包总大小超过 GitHub 单附件的 2 GiB 上限，请保留所有分卷。不加 `--offline` 时，有素材的位置参数命令仍生成联调包。

```powershell
python -m installer.build_installer 'D:\path\PvZ 2 SHUTTLE v26.11.1.apk' 'D:\path\main.460.com.ea.game.pvz2_shu.obb'
python -m unittest -v test_inputs installer.test_installer installer.test_package
```

`--build` 可指定宿主的输出目录。`--clang64` 可指定包含 `bin` 和 `share/licenses` 的 MSYS2 CLANG64 目录。`--consent-dll` 可选择已构建的协议表单 DLL。`--iscc` 可指定 `ISCC.exe`。

### t1 Windows x64 签名 AOT

签名 AOT 清单和 Windows 宿主必须来自同一跨机构建产物。构建脚本要求同时传入它们，避免把一个构建的宿主与另一个构建生成的预编译单元混用。ARM64 保留原有命令，不传 AOT 参数。

    python -m installer.build_installer --offline --bundle-webview2 --split --arch x64 --aot-manifest path/to/manifest.json --aot-host path/to/shuttle-window.exe shuttle.apk main.460.com.ea.game.pvz2_shu.obb
