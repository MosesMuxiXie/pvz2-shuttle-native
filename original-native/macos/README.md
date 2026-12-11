# macOS 原版移植

## 安装

打开 Apple Silicon 的 `.pkg` 安装程序，完成向导后从「应用程序」启动 `PvZ 2 SHUTTLE.app`。首次启动时依次选择原版 26.11.1 APK 和 `main.460.com.ea.game.pvz2_shu.obb`。应用通过 SHA-256 校验素材，将副本和游戏数据保存在 `~/Library/Application Support/PvZ2SHUTTLE-OriginalNative`。导入过程需要约 2.2 GB 可用空间。

Apple Silicon 宿主使用 AppKit、CAMetalLayer、ANGLE 和 WKWebView，从 APK 加载 ARM64 游戏代码。支持 macOS 14 及以上。应用使用 ad-hoc 签名，安装程序未签名、未公证。已在 macOS 15 ARM64 构建机器安装开发版 9，并核对安装收据、应用签名、架构和内容。Intel Mac 仍需接入 Darwin x86_64 游戏代码翻译与调用后端。[安装验证记录](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/48701678973)

## 存档与快捷键

在应用菜单打开 **存档管理**，确认重启后可恢复安卓 `pp.dat`、`ppshuttle.dat` 或 `.bak` 备份，也可以把当前存档导出为 `pp.dat`。恢复成功后保留上一份存档为 `pp.before-import.dat`，随后启动游戏加载导入的进度。

游戏中可用 `1–8`（含小键盘）点击左侧卡槽，`S` 点击铲子，空格点击光标所在的位置。战斗画面出现暂停按钮时，`P` 点击右上角的暂停按钮。使用菜单里的「继续」回到战斗。`Esc` 对应安卓返回。协议和输入框仍可照常使用键盘。

## 构建

在 GitHub Actions 中运行 **Build Apple Silicon application** 可以编译公开版。原生 ARM64 构建会运行存档回归测试。工作流使用 `pkgbuild` 打包，再用系统安装器安装到 `/Applications`。它检查安装收据、应用签名和架构，并逐文件比较安装前后的内容。成功后可从该次运行的 Artifacts 下载包含 `.pkg` 的归档。

在 `original-native` 目录运行。构建输入使用与 Windows 相同的固定上游源码归档和 texture2ddecoder 1.0.6。需要 Python 3.11 或更高版本、GNU patch、支持 Darwin 的 Clang、ld64.lld 和 macOS SDK。本次交叉编译使用 14.5 SDK。在 Windows 上将 Git for Windows 的 `usr/bin` 加入 PATH，以便找到 patch。

```text
python macos/build_host.py --sdk <MacOSX14.5.sdk> --clang <clang> --lld <ld64.lld>
python -m macos.package --public --signer <rcodesign>
```

将 Electron 38.0.0 Darwin ARM64 归档 `electron-v38.0.0-darwin-arm64.zip` 放入 `build/macos-toolchain`。打包脚本从该归档取出两份 ANGLE 动态库和许可，使用 rcodesign 0.29.0 生成 ad-hoc 签名，并校验宿主、动态库、签名、素材清单、可执行权限以及 ZIP 完整性。输出在 `build/installer`。

本地开发包可用 `python -m macos.package <apk> <obb> --signer <rcodesign>` 生成。生成的开发归档包含 APK 和 OBB，供本地测试。

在 macOS 上从 `original-native` 运行存档回归测试。测试只使用临时合成存档，不需要游戏素材。

```sh
mkdir -p build/macos-tests
xcrun clang -fobjc-arc -Wall -Wextra -Werror macos/test_save_manager.m save-profile.c \
  -framework AppKit -framework Foundation -framework UniformTypeIdentifiers -o build/macos-tests/save-manager
build/macos-tests/save-manager
```
