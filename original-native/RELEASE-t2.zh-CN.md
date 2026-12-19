# PvZ 2 SHUTTLE 26.11.1 t2 候选验收

**正式 [GitHub Release](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t2) 已发布，四个平台的标准包和完整离线包共 8 套均构建成功，严格发布检查通过。** Release 包含 13 个安装文件、4 份平台校验表、全局校验表和签名更新清单。大型 Windows ARM64 与 macOS 离线包由 [Actions 发布任务](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50420855906)直接从已验证产物转存并复核，未下载到本机。本记录对应 [t2 计划](PLAN-t2.zh-CN.md) 和 [候选源码 f532999](https://github.com/MosesMuxiXie/pvz2-shuttle-native/commit/f5329999fa5435e5d257588cc69b90387bcff6f9)。游戏版本 26.11.1，核心 460.11，发布标签为 `original-native-26.11.1-t2`。

| 平台 | 构建与校验 | 运行验收 |
| --- | --- | --- |
| Windows x64 | 标准包及 3 文件离线包通过，签名 AOT 验证通过 | 隔离离线安装，首关结算、退出、重启读档、旧档及扩展回归通过，范围见下文 |
| Windows ARM64 | [标准包及 3 文件离线包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50382528466/job/155438869491)通过 | [原生 runner](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50382528466/job/155442490940) 安装、启动和日志通过，未运行整关 |
| Apple Silicon | [标准包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50385383655/job/155448994366)和[单文件离线包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50385383655/job/155453911187) | 构建与产物校验通过，未做实机验收 |
| Intel Mac | [标准包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50385383655/job/155448994833)和[双卷离线包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50385383655/job/155453911231) | 构建与产物校验通过，未做实机验收 |

## 间接跳转修复

Windows x64 和 Intel Mac 分别解析最终主模块、补充缓存，再在独立进程中加载预编译结果，按实际库基址检查核心初始化后的调度。两端均为 **静态 9,954/9,954，初始化后 9,954/9,954，固定重点 51/51**。两端的目标清单和逐表覆盖明细分别逐字节一致。缓存补足列仅统计未在主模块登记、由预生成缓存提供的目标。客户端保持严格 cache-only。

| 库 | 原排查表数 / 目标数 | t2 表数 / 目标数 | 主模块 | 缓存补足 | 缺失 | 重点 | 未解析候选 | 待分类返回位置 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `libPVZ2.so` | 1,154 / 8,216 | 1,183 / 8,436 | 7,071 | 1,365 | 0 | 31 | 67 | 661 |
| `libczProject.so` | 69 / 492 | 69 / 492 | 475 | 17 | 0 | 20 | 3 | 0 |
| `libc++_shared.so` | 73 / 576 | 73 / 576 | 51 | 525 | 0 | 0 | 11 | 58 |
| `libcrashlytics.so` | 54 / 450 | 54 / 450 | 342 | 108 | 0 | 0 | 0 | 0 |
| `libNimble.so` | 0 / 0 | 0 / 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **合计** | **1,350 / 9,734** | **1,379 / 9,954** | **7,939** | **2,015** | **0** | **51** | **81** | **719** |

原排查的 t1 潜在缺口为 Windows 1,769 个、Intel 1,762 个。该数字来自静态扫描，不能折算成实际崩溃次数。新增 29 张表和 220 个去重目标均来自游戏库。扩大扫描范围后增加 27 张表、207 个目标，随后两轮实测又补入 2 张表、13 个目标。其余四库表数和目标数均保持不变。

### 已知故障与分支证据

- [固定样本](aot-regressions.json)的 9 张表共 230 个索引、51 个去重目标，t1 缺少 43 个独立入口。对正式 APK 推导结果逐项比较，含三张排序表的索引 0–5、教程表的索引 0–7，以及 150 项表中均指向 `+0x200FD68` 的索引 0 和 149。另核对 261、319、320 项大表。原日志涉及的 `+0x1DC5AE0`、`+0x200FD68` 及历史教程点 `+0xFC6EDC` 均通过两端检查。
- 9,941 项候选在埃及战斗中缺少 `+0x1E0E5F4`，随后的 9,949 项候选在埃及扩展第 8 关僵王战中缺少 `+0xE1FDFC`。两次均判失败。分别固定 `BR +0x1E0E5F0` 的 8 个目标和 `BR +0xE1FDF8` 的 5 个目标，核对库摘要、表字节和映射后纳入最终候选。这两张表的上界依赖指定版本的回归样本，尚无通用索引上界证明。
- Windows 实测经过教程、图鉴排序和上述战斗场景。未采集逐条 BR 的运行时索引，无法确认每个分支均在游戏中执行。Mac 修正了首帧后故障丢失首帧历史的问题，首帧前失败、首帧后失败和正常退出由日志测试覆盖。
- 81 处候选中，72 处索引上界未证实、8 处表地址未解析、1 处绝对地址槽未解析。另有 719 个待分类的间接调用返回位置。原排查约 93 张表、约 1,080 个返回位置与本次的筛选口径不同，未作逐条消除推断。零缺失结论限于已登记目标，仍可能有未识别的运行路径。

### 构建输入与签名证据

两端函数均为 171,373/171,373，与 t1 一致。宿主桩 65,535/65,535、跳转辅助 2/2、回调 236/236、返回点 236、原离线入口 256/256。初始化检查记录 36,818 个变化槽位和 2,540 次查找。两端使用 `snx-abi-18`、`x86-64+cx16` 与 ScarletNX `f5c2fa84` 的 t2 补丁，Windows 使用 LLVM 23.1.5，Intel 使用 LLVM 22.1.8。

| 对象 | SHA-256 |
| --- | --- |
| APK | `003f08210bbe737ffa5315dda2d5b8aed836aa59ebd52ada0dfa5c9dcedc716a` |
| OBB 460.9 | `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be` |
| `libNimble.so` | `23bfd5cb60f4df4eb4da5928b1b2755f8787474bfbcc106b8a8c4a2244454cce` |
| `libPVZ2.so` | `3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944` |
| `libc++_shared.so` | `83269b3124a287fac36b17c9fb64beb398c83dad6677b19ce63cf80d09966fd7` |
| `libcrashlytics.so` | `49b47b326d3045a1e7c1128fa532a2e4a01964ae2d2841cb723152c80fa26494` |
| `libczProject.so` | `0083d72b1fde41f284a5c42ef3a86ac2c5f1f6820d544df5f340729de05b0c19` |
| 两端目标清单 | `08f2890cc85d06cf78b203eab32629ab20117b1725863de6faf879e5ae8abb75` |
| 两端逐表覆盖明细 | `18acfea3589fc7c58c668af2dfad8490fb06ad6676de5664ebfc2e42b418bb58` |
| Windows x64 宿主 | `a5b290d425747a2e08106dd849d097901aabc139ec846946f319a935a0308cfe` |
| Windows ARM64 宿主 | `472d54d86bcca9b0cd50e12bcfd698ddc7ab69131bdec67ee37c115e43d3d992` |
| Windows x64 签名 AOT 清单 | `a5cf89d8f64000adda34394feee4300d3f3995ddfea88abdfc76c119d37cc8f9` |
| Windows x64 主模块（517,078,528 字节） | `387218e3d4ffed8005c13dbb82a90258da56ef20a29092f6d59b24dd35f3c4b0` |
| Windows x64 补充缓存（20,988,245 字节） | `d2342e0f54864d3f982f230545f5973a1330d5d19ea698cd3a08994c69d2bbca` |
| Windows x64 覆盖报告（1,181 字节） | `b5ae5dfdc26549bc6d98560f1dbdb6683c80f7f345b5cd4bfa3fd7f240f9e359` |
| Intel Mac 签名 AOT 清单 | `96e22f6db813722791c5ebd4af4bba551d0995ff4be49b12cd0a5f134a5df549` |
| Intel Mac 主模块（580,854,648 字节） | `6d77ac239c00a197e243b0186d8fea29928987976676a1a292424471f4cbc57d` |
| Intel Mac 补充缓存（21,737,348 字节） | `4a77ee84cbf798b1e5f2a6e1d75c977bc58c039662b29dbd9356cecf738d592a` |
| Intel Mac 覆盖报告（1,101 字节） | `0e5186dcd3af85a309a1d4525bf414bca7e9867f7c43de4b99e03405f56d41c8` |

## Windows 验收

Windows x64 使用同一候选生成的 `TEST-` 完整离线包隔离安装。该包使用独立安装标识，关闭卸载注册和快捷方式，避免影响日常安装。实测入口摘要为 `69fcf8624c74c6d8ed820b444893f44338fbb2ddafe7bd6320eea1a294f81c04`。公开版式离线包和隔离包分别核对全部分卷摘要。下方文件表列出公开版式，实测使用隔离安装后的宿主及原样签名组件。

| 场景 | 首帧 | 会话时长 | 核对结果 |
| --- | ---: | ---: | --- |
| 离线首关 | 8.266 秒 | 196.16 秒 | 从已完成首次声明、尚未开始冒险的测试档副本进入，经开场、种植、战斗、奖励和向日葵解锁，到达第 2 天 |
| 退出后重启 | 8.281 秒 | 38.63 秒 | 复用同一隔离档，从菜单再次进入第 2 天，识别到向日葵教学，`reloaded=true` |
| 安卓测试档副本 | 8.766 秒 | 1,951.82 秒 | 切换世界、地图、埃及扩展关、选卡、图鉴和断网提示 |
| 旧 PC 测试档副本 | 8.281 秒 | 168.79 秒 | 正常加载，进入原有第 2 天进度 |

以上四次进程均正常退出，退出码 0。逐份复算日志摘要，扫描全程确认 9,954/9,954、强制离线回退及存档加载，未出现 `AOT-001/002/003`、未定义指令、`guest_fault`、致命错误或运行时翻译。图像复核覆盖首关奖励和两次第 2 天画面。空白档在首次声明处停止，未代填声明。测试档、关键帧和使用者日志均留在本机。

- 单独用隔离安装的 `ShuttleNative.exe --import-save` 导入安卓测试档，核对导入内容、旧档备份和源文件保持完整。正常宿主读档并退出后，`--backup-save` 导出与当前存档逐字节一致。未操作真实玩家档或图形化文件选择器。
- 核心扩展回归覆盖埃及 Expand 8 僵王战，越过前次故障场景，正常进入战败结算并返回地图。埃及 Extra 1 配对小游戏和 Expand 1 固定植物关也正常战败返回。Expand 2 选满 8 张卡后开战，经暂停菜单返回地图。这些是稳定性检查，未验证上述扩展关的胜利结算。
- 植物图鉴切换默认、阳光消耗、等级、字母顺序和离下一级最近五种排序，查看豌豆射手详情与僵尸页。碎片只有 6/20，仅验证升级条件。未付费强化或更改资源。离线入口显示网络未连接，关闭后可以继续操作。未发现可玩的时空回响、潘妮追击入口，未验证联网活动、在线 CDN 恢复及其他未开放内容。
- Windows ARM64 在 Windows 11 ARM 原生 Cobalt 100 runner 上核对分卷并安装，检查 APK、OBB、宿主架构、原生运行模式和日志。首帧 63.3 秒，继续观察 60 秒，宿主摘要保持一致。各平台均未新增低内存设备结论。

### 本地 MCP 使用方式

[shuttle_mcp.py](shuttle_mcp.py) 使用标准输入输出，依赖 Python、MCP、Pillow 和 pywin32。仅在本机测试环境运行，安装包不含控制服务。测试使用独立 Windows 桌面，按进程和窗口校验操作，仅读取游戏客户区，未使用 Computer Use 接管。

```powershell
python shuttle_mcp.py --install "$install" --media "$setup" --fixture "$testGameData"
```

在 `original-native` 目录执行，三个参数依次指向隔离安装目录、已核对分卷的入口 EXE 和获准的测试档数据目录。客户端调用 `shuttle_start(profile="copy", network="offline")` 获取会话编号。用该编号调用 `shuttle_run_scenario` 启动[首关流程](shuttle_scenario.py)，再用 `shuttle_wait(until="job")` 分段等待。可用 `shuttle_observe` 获取新画面，向 `shuttle_act` 传入单次有效的观测编号。按需调用 `shuttle_restart` 重启，最后调用 `shuttle_finish` 正常退出。首次声明需由使用者自行完成。

## 构建与更新检查

三次 Actions 运行的源码提交均为 `f5329999fa5435e5d257588cc69b90387bcff6f9`。下列时间为本轮单次记录。CI 用时按运行创建到最后更新计算，包含排队和产物传输。

| 运行 | 用时 | 检查内容 |
| --- | --- | --- |
| Windows x64 本机 | 宿主 16.86 秒，AOT 生成约 126 秒，独立验证约 27 秒，标准包 51.45 秒，离线包 51.17 秒 | 宿主、预生成组件、签名清单、分卷和隔离安装 |
| [Windows ARM64](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50382528466) | 10 分 15 秒 | 标准包摘要、离线分卷逐文件复核及原生安装启动 |
| [Intel AOT 生产](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50382520471) | 13 分 41 秒 | 无窗口生成，在[第二台 Intel 构建机](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50382520471/job/155445666327)独立加载，复查初始化及覆盖 |
| [macOS 双架构打包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/50385383655) | 22 分 43 秒 | 两个标准包和两个离线包任务成功，Intel 签名清单及三组件摘要与本机逐项一致 |

Mac 两种架构完成构建期测试、架构、依赖、最低系统版本、版本标签、签名及解包内容核对。离线包从本次标准包提取应用，加入核验过的 APK 和 OBB 后重新临时签名，解包比较应用目录。Intel 离线包分卷前为 2,183,264,736 字节，挂载后经 `cmp` 核对一致。跨构建机加载任务已在 AOT 生产阶段完成，打包阶段按配置跳过重复生产。没有执行安装后游戏启动和首帧检查。Mac 应用为临时签名，安装包未使用 Apple Developer ID 签名，也未经过 Apple 公证。

- 本机 66 项原生、29 项安装器、7 项启动器模型和 1 项打包页面测试共 **103 项全部通过，无跳过**。包含补丁应用、正式输入、460.1 / 460.2 / 460.9 历史 OBB、越界和寄存器改写反例、缓存失效、报告篡改、首帧后故障和 MCP 会话隔离。
- [release_gate.py](release_gate.py) 使用四个本地标准包、两端签名 AOT 和 Ed25519 签名更新清单严格检查，错误列表为空，未使用 `--allow-unverified`。用 t1 及 t2 启动器模型复验实际签名，四架构均可从 t1 选择匹配的 t2 标准包，拒绝篡改、未验签、同版更新和降级。离线分卷不进入单文件更新清单。
- 标准包均在本机复算摘要。Windows x64 离线包在本机生成并逐卷复算。Windows ARM64 和两种 Mac 的离线包只在 Actions 校验，另核对各任务日志和短期产物记录，未下载至本机。Actions 产物保留期为一天，归档 ZIP 的大小和摘要与内部安装文件分别记录。

## 文件清单

与 [t1](RELEASE-t1.zh-CN.md) 比较，单位为字节。离线总大小按安装入口和数据卷求和，不含校验表。

| 平台 | 标准包 | 较 t1 | 完整离线包 | 较 t1 | 离线文件数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Windows-x64 | 438,040,257 | +551,532 | 2,572,275,334 | +551,526 | 3 |
| Windows-arm64 | 297,710,166 | +7,210 | 2,431,930,203 | +7,223 | 3 |
| macOS-arm64 | 12,325,381 | -376 | 2,093,435,206 | -393 | 1 |
| macOS-x86_64 | 102,379,859 | +311,633 | 2,183,739,159 | +273,717 | 2 |

下表为安装文件本身和签名更新清单的摘要。Windows 的 EXE 与两卷 BIN 应在同一目录。Intel Mac 的 DMG 与 DMGPART 应在同一目录，从 DMG 打开。

| 文件 | 字节数 | SHA-256 |
| --- | ---: | --- |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe` | 438,040,257 | `38c707092f5eb20bf8da19023ee010c25d5f077699bac7304248bd7d1ab07dbd` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe` | 297,710,166 | `053aa37cfd61579aa980d14345354b0ae1bd5156bf17237a53715f597264b439` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg` | 12,325,381 | `48f390885daba92b4eb6e658e4510569a7e354cd64d8619f3a20a1b9392988f8` |
| `PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg` | 102,379,859 | `382796817f6a7e8e7b0f309ab210b4ceb84f8079828ef4fb1c096d7339165ef4` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe` | 2,106,178 | `bc759fd29fa34f46602250682dbc696e557281f542fdd7ea564372c8e22d79e5` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-1.bin` | 1,897,893,632 | `9d11ff1c7dd0b9d9b6edc6b927d5184f0bff1a61bb1a192f052aa5b6ba6e63de` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-2.bin` | 672,275,524 | `c518a203e47fa5c21aaf1d8bbf67d8a368dd1d023420e2398ddd586eaa2119c0` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-1.bin` | 1,897,895,680 | `cf15313afe8c00f0ca6b0dd0213717dc337edaa11193005a4f0f5a0d9e8352f4` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-2.bin` | 531,930,439 | `642ac15a01bfacf2cf737846e9a1296712ce461c274741500cce12fa11cacb47` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe` | 2,104,084 | `ba740f26f456a6f3f4053b638bf08ea3e43f7b84bd3baead6d3be45642ec2677` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg` | 2,093,435,206 | `bf8bff444dcbdd5cdffda397271d61ef3cfadf4919682fff835845ad2395d7cd` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.002.dmgpart` | 296,290,527 | `64f1124a95d8f1047ffc9deaf063dc227f19172196d60d79aa7da4fc28953f9d` |
| `PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.dmg` | 1,887,448,632 | `ab1d008b01bf3ac28a270195ae2043ce6057c594a19167d53318e8726d1d58c5` |
| `SHA256SUMS-Windows-x64.txt` | 547 | `f24a30813b1563ae52e843681dfafae4ec2a85a5018c463eea46ccad6bcd5494` |
| `SHA256SUMS-Windows-arm64.txt` | 555 | `780b8aaa11166277c7b614004027e48388fa24a83ccf4719a4341c0eca339009` |
| `SHA256SUMS-macOS-arm64.txt` | 254 | `8d002695509d798ddb9790b11dc70ebcdcb4a8ed5079178bdc548059c0778960` |
| `SHA256SUMS-macOS-x86_64.txt` | 396 | `f0b615b3558a0f1c851e624b912f3df74628a49eda4138484d070a678299d839` |
| `desktop-release-manifest.json` | 1,526 | `33808f683f35ff0a9061ea8124ee455e6a376c7818d2ab0ab9d3603a020c0873` |

全局 `SHA256SUMS.txt` 覆盖 18 个安装包、架构校验表与签名清单文件。四个 `SHA256SUMS-<架构>.txt` 分别列出该架构的标准与完整离线包。全局校验表自身的 SHA-256 为 `f5452bb579de9daa6943a8e98e33696982e0ffc098cebec0de46f46c7f68d95f`。
