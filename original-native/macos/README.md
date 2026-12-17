# macOS 原版移植

## 安装

Apple M 系列芯片选 macOS arm64 安装包（macOS 14 起）。Intel 处理器选 macOS x86_64 安装包（macOS 15 起）。[下载 SHUTTLE 26.11.1 t1](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1)

安装后从「应用程序」打开 **PvZ 2 SHUTTLE**。内置版可直接启动。标准版首次安装时在「游戏数据」中选择 26.11.1 APK 和解压出的 main.460 OBB。应用会核对 SHA-256，并在 `~/Library/Application Support/PvZ2SHUTTLE-OriginalNative` 保存副本和游戏进度。导入素材约需 2.2 GB 空间。

Intel Mac 在 ANGLE 无法创建 Metal 显示时，会自动尝试 OpenGL。t1 内置经过签名校验的预编译游戏代码，首次启动无需完整转换。

标准版还支持 460.1 和 460.2 的 OBB。应用会在本机将副本更新到 460.9，校验未通过时可重选文件。[官方版本对照](../installer/README.md)

Apple Silicon 完整离线版直接打开 `.pkg`。Intel Mac 完整离线版请将同名的 `.dmg` 和 `.002.dmgpart` 放在同一文件夹，保留原文件名。打开 `.dmg` 后，运行里面的 `.pkg`。

Apple Silicon 与 Intel 包均通过标准和完整离线包的安装、首帧启动与详细日志检查。Intel 包含 171,373/171,373 函数覆盖的签名 AOT 模块。此次未进行 Mac 关卡游玩验收。应用使用临时签名，安装包未经 Apple Developer ID 签名和公证。[构建与安装记录](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/workflows/macos-arm64.yml)

下载内置包前，建议 Apple 芯片 Mac 预留 6 GB 磁盘空间、配备 8 GB 内存，Intel Mac 预留 10 GB 磁盘空间、配备 16 GB 内存。两者均需 64 位处理器和可用的图形驱动，Apple 芯片版使用 Metal。上述容量是建议值，详见[四个平台的硬件与空间说明](../README.zh-CN.md#硬件与磁盘空间)。

## 启动诊断

t1 在本机记录机型、系统构建号、内存、启动阶段耗时和错误信息。Intel 版还会校验预编译组件并记录更新核心初始化结果。如果提示预编译组件缺失或校验失败，请保留两份日志，核对安装包的 SHA-256，重新安装对应架构的完整程序。无需清空游戏数据。

在访达按 `⌘⇧G`，输入 `~/Library/Logs/PvZ2SHUTTLE-OriginalNative/`。`shuttle-startup.log` 记录本次启动，`shuttle-startup.previous.log` 保留上一次。启动失败时可点「显示日志」。日志只写入本机，分享前请检查路径中的用户名。

当前源码构建的 Intel 版会在共享映射失败时记录 `Intel arena`，包括失败步骤、`errno`、代码区地址和字节数，以及 `/tmp` 可用字节数（`tmp_available`）和进程驻留内存字节数（`rss`）。`-1` 表示查询失败。主模块会尝试匿名内存，写完运行库和游戏代码后再切换页权限。看到 `Intel module: anonymous code RX, rodata R` 表示权限切换成功。运行中追加代码的 JIT 仍使用双重映射。

## 2026 年 12 月 13 日启动验证

旧版转换进度达到 100% 后仍需链接并加载模块。此时可能因内存映射、链接或随后游戏库初始化失败而退出。只凭原来的通用弹窗无法确定具体原因。诊断版会在转换后显示「正在链接并加载游戏代码」，并在失败时记录阶段和底层错误。

Intel 版按实际模块大小分配代码和数据区域，分块写入临时缓存，成功后再替换原文件。[macOS 15.8.3 安装后测试](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/49116394362)中，游戏模块的预留空间由固定 2 GiB 降到约 458 MiB。该数字只计算模块映射，不能代表整个进程的内存用量。小型测试模块还验证了受限文件大小下的转换和截断缓存后的重建。

Intel Mac 一次冷启动和三次缓存重启、Apple 芯片 Mac 首次启动和重启都通过了画面、音频启动和上一次日志保留检查。测试使用标准包和已校验的游戏数据，停在首次使用界面，未进入关卡。

## 存档与快捷键

在应用菜单打开 **存档管理**，确认重启后可恢复安卓 `pp.dat`、`ppshuttle.dat` 或 `.bak` 备份，也可以把当前存档导出为 `pp.dat`。恢复成功后保留上一份存档为 `pp.before-import.dat`，随后启动游戏加载导入的进度。

战斗中，`1` `2` `3` `4` 选前四个卡槽，`Q` `W` `E` `R` 选第 5–8 个卡槽。小键盘 `1–8` 也可选卡。`F` 选叶绿素，`D` 选铲子，`V` 切换加速，空格打开暂停菜单，回车点击光标位置，`Esc` 对应安卓返回。按钮可见时使用，暂停后点「继续」。这些键位从 r8 起生效。t1 新增 `A`，每按一次收集场上可拾取的阳光、金币、宝石、叶绿素和幼苗。暂停和文字输入时无效。

按 `Control-Command-F`，或从菜单栏选择「窗口 → 进入全屏」，即可让游戏铺满整个屏幕。再次按快捷键或移动到屏幕顶部打开菜单栏可退出全屏。

## 构建

在 GitHub Actions 中运行 **Build macOS installers** 可编译标准包。构建机会校验 r5 包和其中两份数据，只将升级所需的差异数据写入标准包。勾选 `startup` 后，在已安装应用的副本上自动点击「开始游戏」。两种架构都检查冷启动和缓存重启，Intel 版额外重启两次。每次检查都要求成功提交首帧、第三帧画面为 1280×720、音频后端启动、首次使用提示出现，且窗口中央区域通过像素检查。测试不会提交协议或填写年龄。

勾选 `offline` 会同时开启上述检查。两个标准包通过后，独立的构建机从同一次运行取出对应架构的标准包，加入经过校验的 APK 和 OBB，重新签名、打包并安装。系统安装器将应用装到 `/Applications`，随后检查签名、架构和逐文件内容，在未导入素材的账户重复启动测试。成功后可从该次运行的 Artifacts 下载两种架构的标准包和内置包。

在 `original-native` 目录运行。构建输入使用与 Windows 相同的固定上游源码归档和 texture2ddecoder 1.0.6。需要 Python 3.11 或更高版本、GNU patch、支持 Darwin 的 Clang、ld64.lld 和 macOS SDK。本次交叉编译使用 14.5 SDK。在 Windows 上将 Git for Windows 的 `usr/bin` 加入 PATH，以便找到 patch。

```text
python macos/build_host.py --sdk <MacOSX14.5.sdk> --clang <clang> --lld <ld64.lld>
python -m macos.package --public --signer <rcodesign>
```

标准包构建前，将 460.9 文件放在 `build/release-inputs/main.460.com.ea.game.pvz2_shu.obb`。将 Electron 38.0.0 Darwin ARM64 归档 `electron-v38.0.0-darwin-arm64.zip` 放入 `build/macos-toolchain`。打包脚本从该归档取出两份 ANGLE 动态库和许可，使用 rcodesign 0.29.0 生成 ad-hoc 签名，并校验宿主、动态库、签名、素材清单、可执行权限以及 ZIP 完整性。输出在 `build/installer`。

本地开发包可用 `python -m macos.package <apk> <obb> --signer <rcodesign>` 生成。生成的开发归档包含 APK 和 OBB，供本地测试。

在 macOS 上从 `original-native` 运行存档回归测试。测试只使用临时合成存档，不需要游戏素材。

```sh
mkdir -p build/macos-tests
xcrun clang -fobjc-arc -Wall -Wextra -Werror macos/test_save_manager.m save-profile.c \
  -framework AppKit -framework Foundation -framework UniformTypeIdentifiers -o build/macos-tests/save-manager
build/macos-tests/save-manager
```
