# SHUTTLE 26.11.1 t3 发布验收记录

[下载 t3](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t3) · [玩家指南](README.zh-CN.md) · [t2 基线](RELEASE-t2.zh-CN.md)

本轮修复了已定位的商店预编译入口缺失，增加了低内存模式、网络内容校验和异常退出记录。**线上活动仍有服务端阻塞，完整离线包仍大于十进制 2 GB。** 大量僵尸同屏闪退未稳定复现，暂时无法确认原因。

## 版本与证据范围

- 标签 `original-native-26.11.1-t3` 指向 `8147035140aef05c07bb8452d788ab4a7b991525`。[发布工作流](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50511292097) 核对来源和离线分卷后发布了 19 个文件。公开后复核了全部文件的大小、SHA-256、最新版更新清单和五份校验表。全局校验表自身的 SHA-256 为 `fda29aa81b899c09e52248ca773adfaeeb0f2670445b5095c815790692fe1b62`。
- 合并后，默认分支的常规 macOS 检查因缺少签名 AOT 输入而失败。`3be1a4d` 将无签名输入时的 Intel 包限定为一次性测试，禁止作为安装包上传。[复跑通过](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50511105954)。正式包仍要求签名，发布标签及安装包未变动。
- Windows x64 本地构建与 [Windows ARM64 原生验收](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50505725010) 均取自 `bc5a58bdda0f96dd99894236ae278318d224c000`。Windows ARM64 从完整离线安装程序启动，在 Cobalt 100 上约 63.3 秒出现首帧，继续观察 60 秒。
- [Intel 组件生成和跨运行器检查](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50503648407) 和 [两种 Mac 的打包与启动](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50505628753) 取自 `520000748aed2629bc39f23d305be5cca0283dc3`。后续两次提交只改 Windows 专用逻辑和测试。标准包在 Actions 中构建并校验。完整离线包展开后在一次性副本上验证冷、热启动，检查可见界面、音频和运行日志。Intel Mac 另做 305 秒观察并检查预编译缓存未变。
- Windows 11 x64 本机物理内存总量约 32,433 MiB。其他三种平台只按 GitHub Actions 验收，没有在玩家的 8 GB Intel Mac 上复现或做商店操作。Mac 应用未使用 Apple Developer ID 签名，未公证。

## 已知商店闪退

`libPVZ2.so` 的故障地址为 `+0x1b4387c`。调用点 `+0xfc0458` 进入 `+0x1b43838`，在 `+0x1b43850` 通过字节表 `+0x881c6c` 分派。表内数据为 `00 00 06 0a 0e 13 1a 20`，8 项共 7 个不同入口，第 4 项对应这次故障。针对该版本 APK 校验边界、指令和目标，保留 [回归样本](aot-regressions.json)。

| 检查 | Windows x64 与 Intel Mac |
| --- | --- |
| 预生成函数 | 171,373 / 171,373 |
| 静态和初始化后各自覆盖 | 11,284 / 11,284，重点目标 58 个 |
| 回调、配置入口 | 236 / 236、256 / 256 |
| 目标清单 SHA-256 | `b3729c393883877067359f99fcf96a9ab9df92f34c19fd1f4be12e44fcc62d50` |
| 逐表记录 SHA-256 | `63f871420368a64722ad7ab625714017cecdf64a0828ed58ab0a067a51620465` |

保持签名和 cache-only。补充了部分无显式上界的表、绝对地址槽和 719 个间接调用返回位置。部分边界来自本版本二进制与相邻区域的约束，仍有 8 处动态候选。已登记集合全覆盖不能证明所有运行路径都已覆盖。可用 [故障收集工具](collect_aot_faults.py) 从本机日志提取库名、相对偏移和次数，供后续复核。

## Windows x64 实测

使用独立桌面、安装目录和测试档副本。测试未付款，未更改玩家存档。正式离线版与隔离测试版分别打包，试装使用隔离版。安装用时 130.68 秒。通过安装目录重新读取的宿主、APK 和 OBB 摘要与构建输入相符。安装器父进程峰值 16,703,488 字节，未统计整个解压进程树。

- **最终宿主** 首关胜利、领取向日葵、进入第二天，关闭后重新加载第二天。两次进程分别运行 216.86 秒和 37.69 秒，均正常退出。旧 PC 进度另行读入第二天。安卓存档导入前后校验备份、正常启动和导出，三项均通过。
- **商店** 最终宿主离线连续进出 30 次，另开详情与奖励预览，遍历 8 个分类并返回地图。联网候选累计 30 次，含一次抓帧超时后重新确认画面继续操作。两种网络模式均未观察到 AOT-003。联网模式使用服务器异常时可见的商店内容。
- **场景回归** 多轮候选独立测试档中，11 轮完成首关并在重启后回到第二天。另有截图超时、控制器暂停或桌面句柄关闭失败，未计入通过。没有覆盖连续通关 10 个不同关卡。
- **持续运行** 候选联网会话连续 7,380.73 秒，商店及古埃及扩展第 8 夜僵王战合计超过两小时，退出码 0。保留 60 轮自动重试的战败结算记录。逐轮按首末战斗截图时间相减再累加超过 30 分钟。没有把战败算作胜利，也没有验证连续半小时同屏高密度或量化爆炸和弹幕峰值。
- **重复进出** 低内存候选另做 20 轮从地图进入同一僵王关、传送带种植、结算和返回地图。按进关前和确认战斗时刻分别取之前最近的 RSS 采样，比较前后各 5 轮均值。地图从 2,364.8 降至 2,355.8 MiB（−0.38%），战斗从 2,351.8 到 2,356.6 MiB（+0.20%）。对应纹理估算分别稳定在 293 和 272 MiB。
- **峰值** 同一僵王场景，t2 高清峰值工作集约 3,897 MiB，t3 低内存模式约 2,588 MiB，下降约 33.6%。画质与帧率同时改变，不能推算同画质收益。首关对照约为 3,179 和 2,379 MiB。

低内存选项使用标准画质、30 FPS 上限，降低分条解码预算（16 → 2 MiB）。ASTC 不同块尺寸及 sRGB 分条结果与整图逐像素核对。保留游戏仍在使用的纹理和特效，不改敌人、伤害或战斗节奏。未独立测得 GPU 显存、Intel 匿名映射实际驻留比例或实体数量。纹理为估算值，场景和关卡资源为线索，不把地址空间预留与 RSS 相加。

## 网络与异常退出

配置和四份关卡归档收到 HTTP 302，跟随后得到网页。请求编号 8 对应的 `main.tar.26.11` 返回 HTTP 500，另外两个 APK 内更新地址返回 HTTP 403。桌面与模拟安卓请求头均未取回可用内容。没有对应的安卓成功样本。**新装首取有效配置、关卡包和真实联网活动仍受阻**。不开放任意第三方服务，不伪造活动结果或奖励。

- 限制 HTTPS、域名、路径和请求头，拒绝重定向。识别 HTML、错误 JSON、长度不符和损坏的 TAR/gzip。没有正式配置样本时只执行已有结构与版本检查。有效缓存可供失败时回退。兼容请求头和错误回调，macOS 启动切换的主动取消单独记录。
- 使用真实 Windows 请求处理代码和替代传输响应，覆盖超时、500、重定向、假成功、缓存损坏和 10 轮断网恢复。对 Windows 缓存文件短时冲突增加有界重试，持续占用时保留原缓存，40 组复测通过。未用模拟结果代替真实 CDN 验收。
- 新增运行、内存、网络、崩溃日志及最近会话快照。常规每 5 秒采样，压力升高时每秒采样，限制单份记录大小。进程外监控结合上次状态和已知异常标记判断退出。强制退出测试记录退出码 42 和 SYS-002，再次启动能读到未结束快照。系统直接终止且证据不足时保留未知原因。只分享检查过的诊断摘要。

## 安装包和更新

按十进制 MB 和 GB 统计。完整包包括启动文件和所有分卷。Windows 保留离线 WebView2 以支持首次声明及启动器，改用固实 LZMA2 压缩。Intel Mac 的 UDRO 和 UDZO 镜像分别为 2,184,308,128 和 2,184,156,263 字节，选择较小的镜像分卷并验证。

| 平台 | 标准版字节 | 完整版合计字节 | 较 t2 完整版变化 |
| --- | ---: | ---: | ---: |
| Windows-x64 | 401,419,512 | 2,482,755,411 | -89,519,923 |
| Windows-arm64 | 297,225,635 | 2,378,549,197 | -53,381,006 |
| macOS-arm64 | 12,415,143 | 2,093,442,327 | +7,121 |
| macOS-x86_64 | 102,705,136 | 2,184,156,998 | +417,839 |

仅原始 OBB 就有 2,096,463,872 字节。Zstandard 19 为 2,042,819,745 字节，XZ / LZMA2 预设 6、7、9 分别为 2,043,693,792、2,043,032,196 和 2,041,771,592 字节。四种方式还原 SHA-256 均一致。4,313 个子组中大量纹理已经压缩，约 565 MB 音频再压仅省约 16 MB，可直接去重部分不足 1 MB。抽样重压未能逐字节还原，未改写游戏资源。这里的最小值仅代表本轮整包实验，未覆盖所有编码器和低配置设备。保留完整离线依赖、AOT 覆盖和原始文件，没有以单个分卷大小代替合计。

| 输入 | SHA-256 |
| --- | --- |
| APK | `003f08210bbe737ffa5315dda2d5b8aed836aa59ebd52ada0dfa5c9dcedc716a` |
| 460.9 OBB | `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be` |
| libPVZ2.so | `3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944` |
| Windows x64 宿主 | `86047f980571b08e6529540d7c0ed931f795c3719d4574b80cda404c339dc9c0` |
| Windows x64 AOT manifest | `de8aec416a30cab42242d1283a3f9c764c809a56727a9dffb1d5a3973950a3ea` |
| Intel Mac AOT manifest | `088d7165a2ba21cbda3b34dfb5c885c39d585713dc75addb0fadc700e9dc62e1` |

本机 71 项原生、29 项安装器、7 项启动器模型及 1 项打包页面测试通过。四个标准安装包和两种签名 AOT 通过严格发布检查。分别以 t2 和 t3 启动器模型校验签名、篡改拒绝、平台选择、同版本及降级拒绝。

## 发布文件

[全局校验表](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/SHA256SUMS.txt) 覆盖其余 18 个文件。安装包沿用 26.11.1 文件名，请按同一标签下载，勿混用各版本分卷。

| 文件 | 字节数 | SHA-256 |
| --- | ---: | --- |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-1.bin` | 1,897,895,680 | `0435deb661a798c10369c16529a2b640cfcd00ee8925f3429f5d93819c139f7e` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-2.bin` | 478,549,332 | `a202a3f70dfc42ec9281627f1bc012806098e54669193aede8f2ab0ba38f8e9c` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe` | 2,104,185 | `aed8df41d5bdf987deed6cad19044151562b984aba925b869ac783e693dd14d9` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-1.bin` | 1,897,893,632 | `c505b0e4f6567acb3d2b4e4329c3ed948d713d3ce91063b4334c2c8838cdf31d` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-2.bin` | 582,755,599 | `52ef4aba21e168d39efafe0e0b1b29fa849ae9875876846fe6243c2f40b22d3b` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe` | 2,106,180 | `199bad4da749fdc99d757d6a92ca318fe6a0021957b673d4519a3588bdfe773b` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg` | 2,093,442,327 | `c9e16af65b0c88508ea3df293a506b29c8840943afb5aa86992248f6c35aaec4` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.002.dmgpart` | 296,573,959 | `559cd7267938a21e967dc73be6192c0ee3ed153cee49b460418d603d3378404f` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.dmg` | 1,887,583,039 | `7ad37e19790dd180c2e21ff8556956b2620cbdf0dfb06e90bc69afb0b285890b` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe` | 297,225,635 | `ad3aea81fea6388bb60be56b8c56e7411fcc6ca9d63aba9824a2f98af55e5488` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe` | 401,419,512 | `ec55720d7273d40e5fbab15bad094c9e8a5307f06a3aecd8b006e343fa29bb17` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg` | 12,415,143 | `eca50ea40bf834e94ada890faea624b05533f00e028af217ae84a26754449387` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg` | 102,705,136 | `e80c824d7f96218c5caff6c98008d0ec50246e7b11f6598c3b92379b72df3e86` |
| `SHA256SUMS-Windows-arm64.txt` | 555 | `e2212d862fdc29a0d16ab5addf409d267957efbe04554e9679d2f09fadf95a22` |
| `SHA256SUMS-Windows-x64.txt` | 547 | `05fe9a131e62abdcba656e3ca98fd830858f3841dcbe91f3c4beaca834c6a4a1` |
| `SHA256SUMS-macOS-arm64.txt` | 254 | `5d912baa2252b53535577ab4597b2c5a4dc1b198d0c2d71cb073e7ee54938e0a` |
| `SHA256SUMS-macOS-x86_64.txt` | 396 | `dcbff2e36145e9fda569cfa189f0359ab1d13b2f5df6e9a263a87a2b931df63b` |
| `SHA256SUMS.txt` | 2,223 | `fda29aa81b899c09e52248ca773adfaeeb0f2670445b5095c815790692fe1b62` |
| `desktop-release-manifest.json` | 1,596 | `fc1bd43dca7e09e450271e064078b4b85ce5d47d6a7154b2a4621409e47bf517` |
