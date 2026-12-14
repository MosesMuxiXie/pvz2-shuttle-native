## PvZ 2 SHUTTLE 26.11.1 r9.2

### Intel Mac 启动修复

- 修复 Intel Mac guest stub 页生成后未刷新指令缓存的问题。该问题可能使翻译器执行到零指令，导致 `libczProject.so` 初始化失败。
- Intel runner 完成标准包和离线内置包测试。冷启动、缓存启动、连续三次缓存启动及离线安装启动均到达首帧和首次使用界面，构造函数 40 与 254 检查通过。
- Intel Mac 离线安装包包含游戏 APK 和 OBB。Windows 与 Apple Silicon Mac 本次没有二进制变更，继续使用 r9 安装包。

### 范围说明

- r9.2 是 Intel Mac 启动修复版本。
- Windows x64 与 Intel Mac 首次启动仍会在本机翻译游戏代码。AOT 预编译和跨机器缓存尚未完成验证。
- 尚未完成 8 GB Intel Mac 实机验证，本次不下调最低硬件要求。
- r9.2 修复依据两份用户日志定位。干净 Intel CI 先后未复现原始构造失败，修复通过新增的 stub 指令缓存刷新和冷/暖启动测试验证。
- 从 r9 安装的启动器可能无法识别带小数的 r9.2 更新。升级 Intel Mac 时请直接下载并运行下方的 macOS x86_64 安装包。

### 验证记录

- 修复前四架构标准包、Intel 冷/缓存启动及 Apple Silicon/Intel 离线启动工作流通过，运行号 49269556815。
- 加入修复后四架构标准包、Intel 冷/缓存启动、离线安装启动工作流通过，运行号 49280470205。
- Windows x64 与 ARM64 r9 下载、安装及启动回归运行号 49291250661。Windows 未改动本轮发行二进制。
- 启动器模型测试 3 项、安装包测试 7 项和 startup report 测试 1 项通过。Playwright 页面测试通过。

### 下载说明

- Intel Mac 请选择 r9.2 的 macOS x86_64 安装包。
- Windows x64、Windows ARM64 和 Apple Silicon Mac 使用 r9 对应安装包。本次没有更改这些平台的程序。
