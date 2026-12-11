# Credits and upstream sources

This desktop port adapts SHUTTLE 26.11.1 and the original Android game for Windows and macOS. Installer users provide their own SHUTTLE APK and OBB. Game materials, names and trademarks belong to their owners.

## Game and mod

- **Plants vs. Zombies 2** is a PopCap Studios game published by Electronic Arts. [Official game page](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) · [PopCap Studios](https://www.ea.com/ea-studios/popcap).
- **SHUTTLE 26.11.1** developers named on the [official SHUTTLE site](https://www.pvz2shuttle.cn/#follow-us-developers) are Plum (李子), [Bilibili](https://space.bilibili.com/3493082827852000) · [YouTube](https://www.youtube.com/channel/UCffFVXpWcI4YTEoOE0f-mjg); Hua Ren Tian Xia You (华人天下游), [Bilibili](https://space.bilibili.com/351004099); and CZ (明非的小樱花), [Bilibili](https://space.bilibili.com/183409126) · [YouTube](https://www.youtube.com/channel/UCCflg30oeDBdCShKtIqajEg).

## Port and translation layer

- **Desktop port, SHUTTLE integration and platform adaptations** are by Mo_XI and contributors to [this port](https://github.com/MosesMuxiXie/pvz2-shuttle-native). The work adapts the existing game and mod for desktop.
- **Android compatibility and translation layer** are based on [Reflourished-Darwin](https://github.com/oenderg/Reflourished-Darwin/tree/9e78183476ededd1f14e5ae83b96f906c4d1052f) by Önder (oenderg) and its contributors, at the pinned source revision. Reflourished-Darwin credits [Husk](https://github.com/Leviidev/Husk), by Levii, as the translation layer it builds on. The port’s patched host incorporates the SHUTTLE-specific game driver, platform services and user interface.
- **ARM64 instruction recompilation for Windows x64 and Intel Mac** uses [ScarletNX](https://github.com/scarletnx/ScarletNX/tree/f5c2fa84d52f75744739c3ad8edef79217f5a42c), at the pinned source revision, by its contributors. The native Windows ARM64 and Apple Silicon hosts run the game’s ARM64 code directly.

## Graphics, image decoding and compression

- **OpenGL ES translation** uses [ANGLE](https://github.com/google/angle). Windows DLLs are built by [mmozeiko/build-angle](https://github.com/mmozeiko/build-angle/releases/tag/2026-11-08) from ANGLE revision [`97d96dab705cf5b856885d42d736e2cd1881a63e`](https://github.com/google/angle/tree/97d96dab705cf5b856885d42d736e2cd1881a63e). macOS ANGLE libraries are taken from the platform graphics archive in [Electron 38.0.0](https://github.com/electron/electron/releases/tag/v38.0.0), which pins [Chromium 140.0.7339.41 and its ANGLE revision](https://raw.githubusercontent.com/electron/electron/v38.0.0/DEPS). The port packages the two ANGLE graphics libraries.
- **ASTC texture decoding** uses [texture2ddecoder 1.0.6](https://github.com/K0lb3/texture2ddecoder) by K0lb3. Its upstream notices credit [Perfare’s AssetStudio](https://github.com/Perfare/AssetStudio), [Ishotihadus’s mikunyan](https://github.com/Ishotihadus/mikunyan), [Maratyszcza’s FP16](https://github.com/Maratyszcza/FP16) and [jtbr’s endianness header](https://gist.github.com/jtbr/7a43e6281e6cca353b33ee501421860c). Notices are included with the installers.
- **Windows launcher icon decoding** uses [libwebp 1.6.0](https://github.com/webmproject/libwebp/releases/tag/v1.6.0), by the WebM Project, linked statically into the Windows host.
- **Deflate** uses [zlib 1.3.1](https://github.com/madler/zlib/tree/v1.3.1) for the game host and its Android-compatible guest interface. Windows x64 also includes the MSYS2 zlib runtime. **Zstandard decoding** uses Reflourished-Darwin’s vendored [Zstandard 1.5.7](https://github.com/facebook/zstd/tree/v1.5.7) single-file decoder, including [xxHash 0.8.2](https://github.com/Cyan4973/xxHash/tree/v0.8.2).
- **The Intel-instruction recompiler’s deflate implementation** uses [libdeflate 1.26](https://github.com/ebiggers/libdeflate/tree/v1.26), built into the Windows x64 and Intel Mac hosts.

## Packaged runtime libraries

- **Windows x64 LLVM runtime and transitive DLL dependencies** come from the pinned [MSYS2 CLANG64 package manifest](https://github.com/oenderg/Reflourished-Darwin/blob/9e78183476ededd1f14e5ae83b96f906c4d1052f/runtime/win/x64/msys2-clang64.txt) and [MSYS2](https://packages.msys2.org/). The installed host includes LLVM 23.1.5, libc++, libffi, libiconv, libxml2, winpthreads, zlib and Zstandard runtime libraries. LLVM and libc++ are projects of [The LLVM Project](https://llvm.org/); the other libraries retain their upstream credits and notices in the package.
- **Windows ARM64** uses [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261020) by Martin Storsjö. The host statically links its UCRT-compatible compiler runtime and winpthreads.
- **Intel Mac translation runtime** uses [LLVM](https://llvm.org/) 22.1.8 with [Z3](https://github.com/Z3Prover/z3) and [Zstandard](https://github.com/facebook/zstd) 1.5.7. The build copies these libraries and their licenses from [Homebrew](https://brew.sh/) into the app.
- **Windows consent form** uses Microsoft’s statically linked WebView2 loader from [WebView2 SDK 1.0.4370.26](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.4370.26) and the Microsoft Edge [Evergreen WebView2 Runtime](https://learn.microsoft.com/microsoft-edge/webview2/concepts/distribution?form=MM1427).

## Installer tools

- Windows installers use [Inno Setup](https://jrsoftware.org/isinfo.php) by Jordan Russell and Martijn Laan. macOS installers use Apple’s `pkgbuild`. The Apple Silicon app is signed with [rcodesign](https://github.com/indygreg/apple-platform-rs) and the Intel app with Apple’s `codesign`.

## Notices

Source revisions, dependency licenses and third-party copyright notices are recorded alongside the build scripts in `original-native/installer/THIRD-PARTY.txt`, `original-native/installer/texture2ddecoder-notices.txt` and the installer license directories. This credits upstream work used by the port.
