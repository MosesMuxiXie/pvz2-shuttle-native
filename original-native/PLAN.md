# SHUTTLE 26.11.1 桌面原生移植实施计划

交付覆盖 Windows 10 和 11 的 x64 与 ARM64、macOS 的 Apple Silicon 与 Intel。用户已取消其他机型的实机验收要求，交叉构建按产物、架构、依赖和内容校验记录。各目标的当前结果见[项目首页](../README.md)。Intel Mac 仍需连接 Darwin x86_64 游戏翻译后端。完整内容测试仍需可核验的 26.11 在线归档。

规格见 [原生移植设计](../docs/superpowers/specs/2026-12-10-shuttle-native-binary-port-design.md)。

1. 使用 `python -m unittest test_inputs` 验证输入版本检查。用本地完整 APK、OBB 验证发布清单。
2. 编译固定版本的 ScarletNX 和 Windows x64 宿主。用 `probe.c` 从 APK 加载版本专属库，验证真实游戏库函数的返回值，再执行启动构造器和 JNI。保留各阶段日志和退出码。
3. 在独立 Windows 窗口中连接 SHUTTLE 的 JNI 生命周期、原版 OBB、触摸输入、图形和音频。以原版同存档进入主菜单、关卡、结算和重启读档为验收场景。
4. 按同版 Android 实测核对界面、动画、音频和内容。只有可玩客户端通过验收后，才制作独立安装包，并在干净用户环境验证启动、存档和卸载。

上游 x64 端支持启动时生成本机代码缓存。构建端预生成的缓存需要在另一套 Windows 环境通过冷启动和地址布局验证，才能计入安装交付。
