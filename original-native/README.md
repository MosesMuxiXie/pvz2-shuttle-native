# PvZ 2 SHUTTLE 原版桌面移植 · 构建与实测记录

**[下载当前稳定版 26.11.1 安装包](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-r9.2)** · Windows x64 / ARM64 · Apple Silicon / Intel Mac

r10 仍是候选构建，尚未进行正式发布。Windows x64 与 Intel Mac 的签名 cache-only AOT 已通过跨 runner 启动检查，Apple Silicon 与 Windows ARM64 候选安装也已通过托管 runner 检查。完整游戏流程和存档回归尚未验收，正式 r10 发布前请继续使用上方 r9.2 稳定版，并查看 [r10 发布状态](RELEASE-r10.zh-CN.md)。

[English player guide](README.en.md) · [简体中文玩家指南](README.zh-CN.md) · [日本語プレイヤーガイド](README.ja.md)

[四个平台的硬件与磁盘空间](README.zh-CN.md#硬件与磁盘空间) · [当前源码的战斗快捷键](README.zh-CN.md#操作)。下文实测记录中的按键对应当时的版本。

当前公开稳定版为 SHUTTLE 26.11.1 r9.2。Windows x64 稳定版宿主在本机把 APK 内的 ARM64 游戏代码及更新核心翻译为 x64，再通过 Win32、ANGLE、WinMM 和 WebView2 提供窗口、图形、音频与协议表单。r10 候选版在 Windows x64 与 Intel Mac 使用签名的 cache-only AOT 模块。安装后可从开始菜单启动，无需安装 Android 系统或模拟器。下方验收记录主要对应 26.10.1，26.11.1 已验证复兴时代第 2 夜，其他关卡的覆盖情况见下文。本目录构建原生启动诊断、Windows 窗口宿主和独立安装包。开发产物在 `build/bin`，存档和测试数据位于独立数据目录。

26.11.1 的 APK 报告 versionCode 460。开发版 9 的 Windows x64 Setup 在干净目录中仅接收 APK 和 460.9 OBB，安装目录没有独立核心。安装后的宿主从 APK 载入 460.11 核心，首次启动显示原版出生年月和协议表单。使用先前已提交协议的桌面配置，安装版从安卓 `ppshuttle.dat` 恢复进度，并逐字节备份原有桌面存档。在复兴时代第 2 夜用 `2` 选取豌豆射手，在第二行种植后阳光从 100 降到 25，`P` 打开原版暂停菜单。正常退出后，备份工具导出的文件与当前游戏存档逐字节相同。再次正常启动后，游戏读入已导入的进度并返回世界入口。完整的 CDN.26.11 关卡归档仍待取得。

## 26.11.1 安装生命周期和安卓对照

2026 年 12 月 11 日用 dev.9 公开版 x64 Setup 测试卸载和重装。卸载后，游戏程序、安装时复制的 APK 和 OBB、翻译和运行缓存均已移除。`pp.dat`、`pp.before-import.dat` 和 `config/pvz2-config` 的 SHA-256 与卸载前一致。在同一目录重装后，三个文件的哈希仍一致，正常启动后日志报告已载入存档。

独立安卓参考实例中的 26.11.1 启动器显示 OBB 为 460.9、核心为 460.11。设备上的 OBB 和核心哈希与 Windows 输入一致。安卓游戏进程的活动音轨为双声道 32 kHz，Windows 安装版通过 OpenSL ES 打开了相同声道数和采样率的输出。两端都请求了同版主归档及四个在线关卡归档。安卓参考实例在本次请求后 `CDN.26.11` 目录的文件数为零。

复兴时代第 2 夜的 Windows 日志报告咖啡豆音效库加载失败。原版 460.9 OBB 内确有 `SOUNDBANKS/PLANT_COFFEEBEAN.BNK`，大小为 20,494 字节，BKHD 版本字段为 112。OBB 中 507 个 BNK 文件有 20 个使用版本 112，另有 487 个使用版本 140。咖啡豆在安卓同一场景的表现仍待核对。安卓独立启动器中的通知中心和资源增量更新界面仍待移植。

## 26.11.1 开发版 11 存档与安装校验

Windows 11 x64 从开发版 10 升级至开发版 11 后，`pp.dat`、`pp.before-import.dat` 和协议配置均保持原有内容。启动器测试分别锁住当前存档和上一份备份再尝试恢复。两种情况下恢复都返回错误，两个文件的内容保持原样，游戏宿主未启动。Windows 和 macOS 的恢复对话框均可选择包含有效 SHUTTLE 玩家存档的 `.dat` 和 `.bak` 文件。

Windows ARM64 安装包通过二进制架构检查。Apple Silicon 安装包在 macOS 15 ARM64 CI 中通过安装、收据、签名、架构和安装前后文件对比。Windows 10、Windows ARM64 和 macOS 的游玩仍待验证。[macOS 安装验证](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/48722244094)

从 26.11.1 安卓参考实例的 `No_Backup` 目录提取 `pp.dat.bak`，在 Windows 11 x64 的恢复窗口用默认筛选器选中该文件。导入后，`pp.dat` 与安卓源文件逐字节相同。进入古埃及第 5 天（`egypt5`）后，在第一行种下向日葵，阳光从 50 降至 0。本局获得 10 金币，失利后返回地图，正常退出。用普通启动入口重开，在世界入口和古埃及地图均看到 5,690 金币，还可再次选择第 5 天。导入时的金币数为 5,680。

macOS 15 ARM64 另运行了临时存档回归测试，覆盖有效及损坏的备份、锁定当前存档、锁定旧备份。测试调用实际恢复函数，文件选择与确认由测试提供；失败后的两份存档逐字节校验。[macOS 存档回归与安装验证](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/48723414746)

**标题画面与音乐。** 安卓参考实例为 1600×900，Windows x64 的客户区为 1280×720。将标题画面等比缩至 640×360，以云存档、开始、设置、手柄四个按钮分别匹配，在横纵各 ±8 像素的搜索范围内，最佳偏移均为 (0, 0)，像素相关系数为 0.997–0.999。商店的红点状态有差异。通过 Windows 进程回环分别采集安卓参考实例与桌面游戏的音频，原版播放器均报告双声道 32 kHz。将采集结果混为单声道并降至 8 kHz 后，以连续 60 秒的桌面标题音乐分为 30 个两秒片段，在安卓录音中按归一化互相关对齐。相关系数中位数为 0.980，23 个片段达到 0.95。此测量覆盖标题曲；关卡音效、响度及动画时序仍需逐场景核验。

### 古埃及第 5 天的画面与选卡音乐

用同一版本的安卓和 Windows 11 x64 实测画面对照。两端画面等比缩至 640×360 后，在地图和选卡界面各取五个区域，包括第 5 天入口、金币栏、植物卡和开始按钮。在横纵各 ±4 像素内搜索，十处的最佳偏移均为 (0, 0)，相关系数为 0.905–0.967。

选卡音乐使用两端的本机录音。将 Windows 录音分成 29 个两秒片段，每段分别与安卓录音匹配。归一化相关系数的中位数为 0.969，23 段达到 0.95。两端录音电平不同，响度仍待校准。

## 26.11.1 在线关卡归档复查

2026 年 12 月 11 日复查原版客户端使用的站点 `www.pvz2shuttle.cn`。`main.tar.26.11` 返回 HTTP 500 和 HTML 错误页。`cdn_config.json.26.11` 与 `levels_lod.tar.26.11`、`levels_challenges.tar.26.11`、`levels_joust.tar.26.11`、`levels_rifts.tar.26.11` 均返回 HTTP 302，跟随后只收到 HTML 首页。工作区留存的 `CDN.zip` 经清单核对只含 `CDN.26.6` 的总地图与 `Mausoleum17.rton`，SHA-256 为 `d3127658b247c77d558c4ccad2e05f030ee84d7c10b4c3331ef40e41a3f4899f`。全部在线关卡验收仍需要可核验的 26.11 原版归档。

## 26.11.1 开发版 10 画质设置

Windows 11 x64 从开发版 9 升级后，使用开始菜单 **SHUTTLE Settings** 取消「高画质（下次启动）」并确定。第一次启动的原版游戏报告内容高度 768，正常退出后再启动，自动回到 1536，两次均读入原有存档。独立安卓参考实例使用同一 26.11.1 APK、460.9 OBB 和 460.11 核心，取消高画质后同样报告 768，重开启动页时复选框已恢复勾选，再启动游戏报告 1536。Apple Silicon 版在应用菜单提供相同设置，已通过 macOS 15 ARM64 的构建和安装检查。[CI 验证](https://github.com/MosesMuxiXie/pvz2-shuttle-native/actions/runs/48709927309)

## 启动失败时查看日志

包含诊断功能的构建会把启动阶段、系统架构、错误和运行输出写到本机。遇到问题请先保留 `shuttle-startup.log`。如果已经重试过一次，查看同目录的 `shuttle-startup.previous.log`。

| 平台 | 日志目录 |
| --- | --- |
| Windows x64 / ARM64 | `%LOCALAPPDATA%\PvZ2SHUTTLE\OriginalNative\`。无法访问 LocalAppData 时使用临时目录。 |
| Intel Mac / Apple 芯片 Mac | 在访达按 `⌘⇧G`，输入 `~/Library/Logs/PvZ2SHUTTLE-OriginalNative/`。报错时也可点「显示日志」。 |

Windows 点击「开始游戏」后生成日志。如果旧日志被占用，查看 `shuttle-startup.fallback.log`。日志不会自动上传，分享前请检查用户名、文件路径和其他个人信息。

## 2026 年 12 月 13 日开发版升级记录

Windows x64 在原目录升级到基于 26.11.1 r6 的启动诊断开发版。升级前后逐个核对了 24 个文件的 SHA-256，包含 APK、OBB、存档和配置。保留当前安装和存档，旧程序只在下表记录校验值。

| 文件 | 升级前 SHA-256 | 升级后 SHA-256 |
| --- | --- | --- |
| `ShuttleNative.exe` | `B97ED85C0868F32A6DCFDD9097947136546D72F9D541963F2AAE0D4898DE8F45` | `CA0975978F8C7CD776EA7E1081EF3CA7F226E5B086148D0D7758E32329BD7435` |
| `shuttle-window.exe` | `7D2E072D78C17A55051B64D783B0A0CE0336C4FEBDC50692657E09ACDB269106` | `F93C356F1AE7BA239B59528FBD387A02C0D5ABFE4A04314803821FDAAB863E28` |

## 构建

平台交付状态见[项目首页](../README.md)。Windows ARM64 使用原始 ARM64 游戏指令和原生 PE 宿主；Mac 构建细节见 [macOS 说明](macos/README.md)。

需要 Windows x64、Python 3.11 或更高版本，以及 MSYS2 CLANG64。使用 Reflourished-Darwin 提交 `9e78183476ededd1f14e5ae83b96f906c4d1052f` 的 `runtime/win/x64/msys2-clang64.txt` 中的工具版本。ScarletNX 提交为 `f5c2fa84d52f75744739c3ad8edef79217f5a42c`。脚本在本地构建目录解包并应用补丁。上游编译脚本对带空格的构建目录支持有限，可将 `SHUTTLE_BUILD_DIR` 指向单独的无空格路径。

在本目录执行以下命令。

```sh
bash build-probe.sh
bash build-window.sh
python -m unittest -v test_inputs
python run-probe.py "/path/to/game.apk" "/path/to/main.460.com.ea.game.pvz2_shu.obb"
```

若设置了其他构建目录，将同一路径传给 `run-probe.py --build`。该命令先检查 APK、OBB 和 ARM64 游戏库，再运行诊断。日志为 `build/probe.log`。无窗口诊断只加载启动所需的库，不消费 OBB。输入校验和诊断均可独立运行。

## 窗口联调

使用 CLANG64 运行时 DLL 和支持 D3D11 的 x64 ANGLE DLL，EGL 必须导出 `eglGetProcAddress`。在构建目录建立 `game-data/sdcard/Android/obb/com.ea.game.pvz2_shu/`，放入已校验的原名 OBB。诊断命令将已校验的 APK 复制为 `shuttle.apk`。宿主直接加载 26.11.1 APK 内的 460.11 核心。将 CLANG64 的 bin 目录加入当前 shell 的 PATH。从该目录执行：

```sh
TL_X64_OPT=0 TL_X64_JOBS=5 ./bin/shuttle-window.exe shuttle.apk game-data "/path/to/libEGL.dll" "/path/to/libGLESv2.dll" > window.log 2>&1
```

窗口宿主使用 1280×720 的游戏客户区并启用 Windows 高 DPI 感知，支持鼠标拖动映射至原版触摸事件。首次运行会在 `game-data/translated` 生成 x64 代码缓存。Windows 安装包可安装并创建开始菜单入口。

## Windows 宿主联调与安装验收

Windows 宿主已通过原版加载图。线程退出补丁让由游戏创建的工作线程先返回宿主的线程入口，避免 winpthreads 在重编译的帧中展开 Windows 调用栈。离屏测试日志记录了 9,000 次换帧，并记录了一次按下和一次松开被游戏事件循环取走。

独立 Android 实例安装了同一 APK 和经 SHA-256 校验的同一 OBB。启动器将 OBB 识别为 460.9，并在首次运行时将核心库更新到 Build 460.11。2026-12-10 在 Android 测试实例上对 base.apk、main.460 OBB 和外部应用文件目录内已更新的 libczProject.so 执行 sha256sum，三项均与 Windows 安装输入一致。在 26.10.1 测试中，Windows 宿主按原始库名装载同目录的 shuttle-core-460.11.so，安装后启动日志包含 shuttle: using 460.11 core。

加入 ASTC 软件解码后，独立 Windows QA 宿主显示了 SHUTTLE 主菜单，截图保存在 `build/qa-board/astc-scene.png`。另一次 Windows 音频会话检查在宿主前台、最小化和恢复后分别采集 200 次峰值，三种状态下均有 200 次非零读数。

安装包已在含中文和空格的隔离路径安装和升级。升级后的开始菜单快捷方式启动了安装目录内的宿主。首次运行显示原版协议，独立 QA 存档保存了用户在表单内提交的选择。

独立 Windows QA 宿主使用安装器同源的 ANGLE 库，重启后读取原有教程进度。已通关教程第 1、2、3 天，分别获得向日葵、坚果和土豆雷。第 3 天经历失败后重试成功，同一进程随后进入第 4 天并显示失败结算。截图位于 `build/qa-board`，包括 `day2-restart.bmp`、`day2-wallnut.bmp`、`day3-potato-mine.bmp` 和 `tutorial-day4-start.bmp`。原版 OpenSL ES 音频经 Windows WinMM 输出，Windows 音频会话检测到了非零信号。

使用 451.0 核心时，Windows QA 宿主在后期关载入阶段崩溃。替换为本地 SHA-256 已确认的 460.11 候选后，QA 宿主实测进入 Night 2 战斗。候选文件 `work/versions/_incoming/libczProject_official.so` 和 `build/shuttle-core-460.11.so` 的 SHA-256 均为 `0083d72b1fde41f284a5c42ef3a86ac2c5f1f6820d544df5f340729de05b0c19`。Android 测试实例的更新核心具有相同哈希。复兴时代第 2 关已进入选卡与战斗。在线配置请求曾返回 403，复测时重定向到 HTML 首页，资源请求也返回过 500。实例的 CDN.26.10 缓存为空。在线关卡包、所有世界和特殊模式以及逐场景音画一致性仍待验收。

## 2026-12-10 安装包实测记录

安装包 `PvZ2SHUTTLE-OriginalNative-Setup-26.10.1-dev-x64.exe` 大小为 2,488,270,171 字节，SHA-256 为 `A3A89B91C386090B9786FEAB2485A8491487F22AA600B06B1B6293B96233DAE8`。

从开始菜单启动后，安装版读取已提交的协议和教程存档，进入「你的房子－第 2 天」。战斗截图为 `build/qa-board/installed-46011-before-plant.png`。另用同一安装目录的宿主、原版 APK 和 460.11 核心，指定独立的后期测试存档副本，进入复兴时代第 2 夜，完成选卡并种下豌豆射手，阳光从 100 降至 25。截图在 `build/qa-board/installed-advanced-renai2-combat.png`，对应运行日志在 `build/qa-board/installed-advanced-194610/run.log`。

同版 Android 主菜单参考截图为 1600×900，Windows 安装版为 1280×720。将两者等比缩至 640×360 后，上下对照图在 `build/qa-board/android-windows-title-comparison.png`。背景构图、中文开始按钮和底部图标位置相符，商店按钮的通知状态不同。此次对照覆盖主菜单静态画面。

安装版还打开了植物图鉴、豌豆射手详情、僵尸图鉴、能力卡和点歌机。五个场景与 Android 的并排截图存于 `build/qa-board/menus-android-windows.png`，两侧存档进度不同。选择世界和阶段并播放后，Windows 音频会话 200 次采样均为非零，峰值 0.2155882。记录在 `build/qa-board/installed-advanced-194610/jukebox-audio.log`。

原版客户端请求的 `cdn_config.json.26.10`、`main.tar.26.10` 以及 `levels_lod`、`levels_challenges`、`levels_joust`、`levels_rifts` 四个 26.10 归档，本轮请求均返回 HTTP 403。本地 `work/versions/_incoming/CDN.zip` 只包含 26.6 的世界地图和一个关卡文件。完整联网内容验收仍需要同版本服务响应或可核验的 26.10 缓存。

复查配置地址时，服务器重定向到返回 HTML 的首页。另行提供的 56,666 字节 `ppshuttle.dat` 是 RTON 玩家存档，与已有副本的 SHA-256 相同。两者都无法提供缺少的在线关卡归档。

## 2026-12-11 关卡与安装包复核

原版 main.460 OBB 中有 1,809 份 `LevelDefinition`。总地图 `PACKAGES/WORLDMAPDATA.RTON` 有 46 个 `WorldData` 对象。读取各对象中 `m_eventType=level` 的 `m_dataString`，1,248 个节点中有 1,247 个能按路径找到并解码对应的关卡定义，含海盗世界全部 27 个节点和元素任务全部 20 个节点。`thymedevent1` 是唯一在 OBB 关卡目录中找不到匹配文件的引用。逐关可玩性仍需运行验证。

另一组 `PACKAGES/WORLDS/` 分世界地图有 508 个节点，其中 55 个引用未匹配，涉及 49 个不同标识。此前的统计来自这组文件。总地图直接引用海盗世界的 `pirate1` 至 `pirate26`，可以使用原版文件名。

在同版安卓实例上启动游戏后，日志记录了对 `No_Backup/CDN.26.10/packages/worldmapdata.rton` 的查询。该实例的缓存为空，游戏随后完成总地图加载并进入主菜单。Windows 开发版 3 在同一处报告 `CDN.1.1`。开发版 4 实现了原版核心调用的 `ActivityThread.currentApplication()`，返回与 `Activity.getApplication()` 相同的应用对象。Windows x64 安装版通过正常启动器读取存档并进入主菜单，日志中的总地图查询目录已与安卓一致。

本次请求 `cdn_config.json.26.10` 和四个在线关卡归档时，服务器均以 HTTP 302 转到首页。`main.tar.26.10` 返回 HTTP 500。启动器提供的 `CDN.zip` 与本机副本的 SHA-256 均为 `d3127658b247c77d558c4ccad2e05f030ee84d7c10b4c3331ef40e41a3f4899f`，其中只有 26.6 目录下的世界地图和 Mausoleum17 关卡。

在 Windows x64 的同一隔离存档中，将原版 OBB 的总地图复制到 `CDN.26.10/packages/worldmapdata.rton` 后重新启动。空缓存时有三次 RTON 或 JSON 资源大小查询，放入文件后日志变为一次对应 RTON 文件信息查询，游戏随后完成读档。测试使用的原版地图为 468,232 字节，SHA-256 为 `b1cabd58afe1f56ae4ac585d6056ae67897bc2d9b4aa9e241b5f9ab357a3cabc`。唯一未匹配的节点属于世界 ID 89（`thymedevent`），由 `thymedevent_stargate_start` 解锁。

开发版 4 的本机 x64 素材内置安装包为 `build/installer/PvZ2SHUTTLE-OriginalNative-Setup-26.10.1-dev-x64.exe`，大小为 2,488,277,009 字节，SHA-256 为 `3ca4a619d7e4555e18a3213d704121bc35854660931d35f3a875047a48aea72a`。公开安装包在安装时读取玩家选择的 APK、OBB 与更新核心。

## 开发版 5 的战斗快捷键实测

在 Windows 11 x64 的隔离安装目录升级公开安装包后，使用已导入的安卓进度进入复兴时代第 2 夜。按 `P` 打开了原版暂停菜单，点击「继续」后战斗恢复。按 `2` 选择本场第二个卡槽，点击第一行种下豌豆射手，阳光从 100 降到 25。按 `S` 再点击同一格，豌豆射手被铲除。暂停截图和铲除前后画面保存在本地 `build/installer/verification-public-3/原版 测试/dev5-*.png`。

`Esc` 对应安卓返回，在这一关不会切换暂停。教程第 5 天没有显示暂停按钮。战斗快捷键使用 1280×720 原版游戏画面中的触摸位置。

## 开发版 6 的安装与存档实测

2026 年 12 月 11 日，Windows 11 x64 在原隔离目录升级了公开安装包。安装后的宿主接收了七个数据块，解开用原版 OBB 地图制作的测试归档，输出的 468,232 字节与 OBB 原件逐字节相同。测试归档只含这一张地图。新启动器从安卓备份恢复进度，保留了导入前的桌面存档，再次导出的备份与游戏当前存档逐字节相同。

在复兴时代第 2 夜按 `2` 选卡，将鼠标移至第一行第一格，按空格种下豌豆射手。阳光从 100 降到 25。安装、输入、协议配置及存档相关的 24 项自动化测试通过。

## 本地开发包的 SHA-256

下表记录 12 月 10 日的素材内置构建。开发版 6 的公开安装包与校验值见[发行页](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.10.1-dev.6)。

| 平台 | 文件字节数 | SHA-256 |
| --- | ---: | --- |
| Windows x64 | 2,488,270,171 | `A3A89B91C386090B9786FEAB2485A8491487F22AA600B06B1B6293B96233DAE8` |
| Windows ARM64 | 2,431,948,127 | `9F96C63C3928844FB65E8E790083E7F2EC02EF437F2E723E18DBDF53B69F5737` |
| macOS Apple Silicon | 2,151,744,759 | `C6F2BF73CBC6582D4B84A26DF13F0166E077BF8FC19048782FD6D37FA6232A8B` |
