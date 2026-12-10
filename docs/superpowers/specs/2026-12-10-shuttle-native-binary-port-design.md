# SHUTTLE 26.10.1 Windows 原生二进制移植设计

## 目标

为 SHUTTLE 26.10.1 交付独立的 Windows x64 原生应用及安装程序。运行时以用户提供的 APK 中 ARM64 游戏库和配套 OBB 为基准，通过原生二进制重编译与 Windows 平台接口适配保留原版引擎、界面、动画、音频和玩法。

移植代码、构建目录、存档和安装入口独立于 Reimagined。Reimagined 的现有源文件、内容、构建配置和未提交工作保持原样。

## 技术路线

采用 Reflourished-Darwin 使用的原生重编译架构作为研究和实现起点。其宿主层为桌面系统提供图形、输入、音频、文件和 Android API 兼容接口，编译器将游戏 ARM64 代码转为桌面架构可执行代码。上游目前面向 Reflourished 的单一游戏版本；其新版本指南明确要求按库哈希确定地址和 hook 表。SHUTTLE APK 必须建立自己的版本配置和兼容层，不能复用 Reflourished 1.5.0 的地址表。

若本地 SHUTTLE 二进制无法由该架构稳定启动，则在独立项目内评估缺失接口和重编译能力。只有这条路线被证实不可行后，才另行评审原生引擎重建方案。

## 工程边界

新增独立目录 `original-native/`，包括版本锁定的重编译运行时、SHUTTLE 版本适配、构建脚本、测试、Windows 安装器定义和许可证材料。构建输出放入该目录的专属 `build/` 与 `dist/`。

安装器交付 Windows 开始菜单入口和可选桌面快捷方式。安装目录包含 Windows 可执行文件、必要的运行时库、匹配版本的游戏数据和运行说明。用户存档写入独立的 `%LOCALAPPDATA%` 子目录。

原始 APK/OBB 仅作为本地构建输入。仓库不跟踪这两个二进制文件。构建清单记录 APK、OBB、`libPVZ2.so` 的 SHA-256、字节数和转换器版本；版本不匹配时停止构建并指出具体文件。

首个构建输入固定为工作区现有 `PvZ 2 SHUTTLE v26.10.1.apk` 和 `main.460.com.ea.game.pvz2_shu.obb`。已读取 APK 中 ARM64 `libPVZ2.so`，大小为 42,730,120 字节，SHA-256 为 `3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944`。

本地输入实测值如下。

| 输入 | 字节数 | SHA-256 |
| --- | ---: | --- |
| APK | 48,005,393 | `0b7a281f4a61a1c5b98b8e91a6ec237ca687a0aadd16b7057b1cbb0bf5d20adf` |
| OBB | 2,096,463,872 | `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be` |

上游 1.5.0 清单中的 `libPVZ2.so` SHA-256 为 `d3ceccfaba3b6949f5778860d011b4f16bffd26db151f5f06b4bef07a68b5d15`。本地游戏库的 ELF 动态依赖包含 GLES 1/2、OpenSL ES、Nimble、C++ 运行库及 Android 系统库。APK 的 ARM64 目录还包含 `libczProject.so`。阶段 A 必须查明它的加载时机及其对 SHUTTLE 行为的影响。ELF 直接依赖清单只能说明链接关系，无法覆盖通过 JNI 或运行时加载的模块。

## 组件与数据流

1. **版本识别** 校验 APK/OBB 的版本号、包名、大小与 SHA-256，提取 ARM64 库和必要的原生依赖。
2. **SHUTTLE 版本配置** 固定上游重编译器版本、输入库哈希、ELF 基址、`GUEST_*` 地址、hook 站点及 SHUTTLE 自有库的适配信息。
3. **Windows 宿主** 初始化游戏要求的图形、输入、音频、文件系统和平台接口。窗口、分辨率及键鼠映射以原版应用实际行为校准。
4. **游戏数据挂载** 从 OBB 提供原版资源路径与访问语义，保留 APK/OBB 原始字节，不把重建版生成的数据冒充原版数据。
5. **安装器** 安装独立客户端、依赖库、匹配数据和快捷方式。首启失败写入带版本信息的诊断日志。

## 分阶段验收

### A. 二进制可行性

- 确认 SHUTTLE APK 的 ELF、ABI、依赖库、JNI 入口与 Reflourished-Darwin 宿主的兼容边界。
- 为 SHUTTLE 的 `libPVZ2.so` 重新定位宿主所需的函数与 hook 站点。
- 在 Windows x64 原生进程中通过开场，进入主菜单和一个关卡，完成输入、渲染、音频与退出。
- 全程不创建或启动 Android 虚拟设备。

### B. 版本功能适配

- 建立与 APK/OBB 哈希绑定的 SHUTTLE 版本描述。
- 完成主菜单、世界/关卡选择、战斗、胜负结算、存档和启动更新提示等可见流程。
- 对照 SHUTTLE 26.10.1 实际行为建立功能矩阵，逐项实现并留存截图、输入回放和日志。

### C. 全量内容和安装包

- 校验 OBB 中可访问的 26.10.1 关卡、资源和配置，以该 APK/OBB 和同版实机为准逐项核对世界、关卡与特殊模式的入口、数据和表现。旧项目记录的 26 个世界、1,809 个关卡仅作为清点线索。
- 为核心场景、特殊规则、角色行为、声音和动画建立原版对照用例。
- 构建 Windows x64 安装器，在干净 Windows 用户配置中安装、启动、保存、重启和卸载验证。

完整移植的验收条件是所有可见原版入口均有对应实现或明确的源版限制记录，所有受支持玩法均通过原版对照用例，安装器从干净环境可用。阶段 A 通过只表示重编译路线可行，不表示完整移植完成。

## 错误处理与版本隔离

- 未知 APK/OBB 哈希或缺少必需库时，构建失败并输出预期与实际版本信息。
- hook 表或函数地址在运行时无效时，在调用前报出库名、地址和版本配置，避免静默继续。
- 缺少 OBB、数据项或平台接口时记录资源路径和调用上下文，用户界面给出可读错误。
- 每个发布物只对应一个已验证 APK/OBB 组合。更换版本需要重新生成版本配置并重跑回归。

## 测试与发布验证

- 版本清单、ELF 解析、依赖解析、地址范围、hook 唯一性和 OBB 资源索引使用独立自动化测试。
- 每次二进制更新运行 Windows 原生启动冒烟、场景切换、关卡输入和关闭流程。
- 在同版 Android 参考设备和 Windows 客户端上使用相同存档、语言和画面宽高比，记录分辨率、缩放及输入步骤。在同一动画帧对齐主菜单、关卡选择、战斗 HUD 和结算画面，核对裁切、纹理、文字及控件位置。对动画和音效另行录制并核对时序。
- 安装包测试校验安装路径中不含 Reimagined 客户端文件，存档路径独立，桌面入口启动的是原生 Windows 进程。
- 若复用 GPL-2.0 上游代码，保留许可证和修改记录，并为交付物提供对应源代码及许可证信息。

## 已知风险与待验证项

- 上游只支持一个精确游戏构建；其维护文档指出 `libPVZ2.so` 更新后需要重新寻找游戏地址并记录 hook。SHUTTLE 26.10.1 的实际代码与上游目标版本不同，改造规模需由阶段 A 实测确定。
- SHUTTLE APK 含安全壳与 ARM64 游戏库。启动器、JNI 及服务环境对 Windows 宿主的要求要通过调用追踪确认。
- OBB 静态资源覆盖不等于在线服务可用。需要原版联网才能取得的资源、账号和活动能力单独标记并验证。
- 二进制重编译保留原引擎代码路径，宿主平台行为仍需适配和校准。屏幕像素、时序、输入和音频达到目标值后才计入对应模块通过。

## 来源

- 本地基线：工作区提供的 SHUTTLE 26.10.1 APK、OBB，以及 `repo/pvz2-shuttle-pc/docs/superpowers/specs/2026-11-10-native-client-design.md` 中的包名、数据规模和当前重建差异记录。
- Reflourished-Darwin 上游说明：<https://github.com/oenderg/Reflourished-Darwin/blob/main/README.md>。
- 上游新游戏版本适配流程：<https://github.com/oenderg/Reflourished-Darwin/blob/main/docs/NEW-GAME-VERSION.md>。
- 上游 1.5.0 输入清单：<https://github.com/oenderg/Reflourished-Darwin/blob/main/data/game-1.5.0.json>。
- 上游许可证：<https://github.com/oenderg/Reflourished-Darwin/blob/main/LICENSE>。
- Awesome-REA 中的 PvZ 参考案例：<https://github.com/reacher-z/Awesome-REA/blob/main/docs/cases/game-3.md>。
