# macOS 原版开发构建

Apple Silicon 宿主使用 AppKit、CAMetalLayer、ANGLE 和 WKWebView，从经过校验的 APK 加载 ARM64 游戏代码，并在 Application Support 的 PvZ2SHUTTLE-OriginalNative 目录保存游戏数据。支持目标从 macOS 14 开始。开发包使用 ad-hoc 签名，未经过 Apple 公证。

在 original-native 目录运行。构建输入使用与 Windows 相同的固定上游源码归档和 texture2ddecoder 1.0.6。需要 Python 3.11 或更高版本、GNU patch、支持 Darwin 的 Clang、ld64.lld 和 macOS SDK。本次交叉编译使用 14.5 SDK。在 Windows 上将 Git for Windows 的 usr/bin 加入 PATH，以便找到 patch。

```text
python macos/build_host.py --sdk <MacOSX14.5.sdk> --clang <clang> --lld <ld64.lld>
python -m macos.package <apk> <obb> --signer <rcodesign>
```

打包需要 build/shuttle-core-460.11.so，以及放在 build/macos-toolchain 内的 Electron 38.0.0 Darwin ARM64 发布归档 electron-v38.0.0-darwin-arm64.zip。打包脚本只从该归档取出两份 ANGLE 动态库和许可。使用 rcodesign 0.29.0 生成 ad-hoc 签名。脚本校验宿主、动态库、签名代码页、Info.plist、CodeResources，以及 ZIP 内的核心和 OBB。

解压生成的 ZIP 后，将 PvZ 2 SHUTTLE.app 移入“应用程序”。此构建尚无 macOS 运行记录。Intel 的窗口与协议组件可以编译为 x86_64。Windows x64 翻译后端依赖 Win32 内存与线程接口，以及 Windows x64 的函数调用约定，仍需实现 Darwin x86_64 后端并连接到游戏加载器。
