# PvZ 2 SHUTTLE 26.11.1 t1 发布验收

[正式版下载](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) · [更新清单](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/desktop-release-manifest.json) · [SHA-256 校验表](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/SHA256SUMS.txt)

发行标签为 `original-native-26.11.1-t1`。游戏内容版本仍为 26.11.1。r10 是开发期编号，未作为正式版发布。下列结果对应 [t1 发行范围](PLAN-t1.zh-CN.md)。

## 安装包与启动

| 平台 | 标准版字节数 | 完整离线版总字节数 | 离线版文件数 |
| --- | ---: | ---: | ---: |
| Windows-x64 | 437,488,725 | 2,571,723,808 | 3 |
| Windows-arm64 | 297,702,956 | 2,431,922,980 | 3 |
| macOS-arm64 | 12,325,757 | 2,093,435,599 | 1 |
| macOS-x86_64 | 102,068,226 | 2,183,465,442 | 2 |

- Windows x64 的完整离线版已在隔离目录安装。安装后对 APK、OBB、宿主、预编译组件和签名进行了校验。实机确认离线游玩、完整关卡结算和重启读档。
- [Windows ARM64 原生验收](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50041074020) 通过安装、启动和详细日志检查。该次验收使用从 t1 源码构建的测试安装包。
- [macOS 正式候选构建](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50077047899) 对 Apple Silicon 和 Intel Mac 的标准包、完整离线包执行了安装、首帧、窗口内容、音频启动和日志检查。离线启动检查强制使用本地 CDN 回退路径。Intel 分卷镜像挂载后，内部安装包与分卷前的文件逐字节一致。
- 完整关卡实测范围限于 Windows x64。未单独测试 8 GB 设备，硬件建议保持不变。Mac 应用为临时签名，安装包未使用 Apple Developer ID 签名，也未经过 Apple 公证。

### Mac 完整离线包的首帧记录

下表列出本次 GitHub 托管环境中的单次观测值。计时采用 `stage=14-first-frame`，驻留内存来自首次使用界面显示后的进程采样。采样值不代表峰值或最低硬件要求。

| 验收日志 | 冷启动首帧 | 再次启动首帧 | 冷启动驻留内存 |
| --- | ---: | ---: | ---: |
| [Apple Silicon](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50077047899/job/154405366810) | 6.010 秒 | 4.640 秒 | 1,132,336 KiB |
| [Intel Mac](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50077047899/job/154405366701) | 41.618 秒 | 20.927 秒 | 2,833,980 KiB |

## 预编译组件

Windows x64 和 Intel Mac 的签名清单均覆盖 171,373 / 171,373 个函数。Windows ARM64 与 Apple Silicon 原生运行。

- Windows x64 的覆盖报告绑定已验收的宿主 SHA-256。签名清单 SHA-256 为 `216ace80abf2e065235d3a603295cc4b9cf096516354bbade0f528194a66588c`。
- Intel Mac 的本机核验使用与 [打包任务](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50077047899/job/154387426514) 记录一致的模块、缓存及覆盖报告。签名清单 SHA-256 为 `787475c073fe3af07423e8c45235d72742fd1095461c5df39155b158129d8d2c`。
- 两个平台均在本机验证清单的 Ed25519 签名，逐文件核对组件长度和 SHA-256，并检查初始化回调及覆盖报告。

## 自动化测试与发行检查

- 53 项原生测试、29 项安装器测试、6 项启动器模型测试及 1 项打包页面测试通过，无跳过。历史 OBB 测试使用 460.1、460.2 和 460.9 三份样本。
- Windows 安装包与数据分卷在本机逐个计算 SHA-256。Mac 大包由 Actions 计算 SHA-256，本机核对 Actions 记录与 GitHub Release API 提供的文件名、字节数和摘要，没有在 Windows 重新下载整套 Mac 安装包。
- [第二次 Mac 附件核对](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50091583924) 复用同一批验收产物，7 个文件的大小和 SHA-256 与原打包任务、草稿附件一致。
- `release_gate.py` 严格模式通过。四个标准包的正式下载地址、大小和 SHA-256 均包含在 Ed25519 签名更新清单中。分卷离线包单独列入校验表，启动器不会将分卷入口当作单文件更新。
- 使用 t1 启动器模型复验签名和各架构安装包选择，确认拒绝篡改、重复更新与降级。旧启动器可能无法识别 t1 标签，建议从 r9 或 r9.2 手动升级。

| 发布文件 | SHA-256 |
| --- | --- |
| `desktop-release-manifest.json` | `b1afbdef3290b5e49ff935c051a74985ac636cc57631e839dfafaf4b46d7d8fe` |
| `SHA256SUMS.txt` | `3d94424d0124ba26a83e4859e1f436732baf98c3fb73aed49d37944e23574cd5` |
