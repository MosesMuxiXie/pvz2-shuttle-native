# 接手参考：环境、证据与恢复命令

环境再核验日期2026-11-13。所有机器路径只是当前主机位置，跨机必须重新配置和验证；不是发行客户端依赖。

> [第三轮参考漂移](../audits/2026-11-13-native-verification-3.md)及[第四轮只读复核](../audits/2026-11-13-native-verification-4.md)恢复了ADB，但启动器运行期间数据由460.1变460.9、OBB变更，末次ready=false；APK和核心460.10不变。新OBB已私有归档并核SHA，见[漂移记录](../evidence/reference-drift-2026-11-13.json)。以下固定原包路径仍指旧归档，不可当设备当前输入。先P01.1隔离/控制自动更新再采样，不盲目还原用户档或更新配置；当前日志在build/audit/20261113T031213Z-verification3/。

> **第五轮当前状态：** [只读复核](../audits/2026-11-13-native-verification-5.md)未启动原版/模拟器，`emulator-5554 not found`、ready=false；最后观察的设备460.9不当当前在线证明。其私有OBB归档已重核SHA一致；旧460.1归档与它隔离。P01.1隔离/更新控制未关闭，以下启动命令仅在选定可信隔离组合后执行。本轮证据在`build/audit/20261113T085232Z-verification5/`。

> **第六轮复核：** [新报告](../audits/2026-11-13-native-verification-6.md)中设备仍未连接、ready=false，未启动原版/模拟器。旧归档APK/OBB/blob与真实解压流本轮一致；460.9私有归档沿用第五轮核验，未重核或替换基线。工具路径存在；缺口仍是参考隔离/更新控制、同版证据与同提交CI。日志在`build/audit/20261113T095833Z-verification6/`。

> **第七轮复核：** [新报告](../audits/2026-11-13-native-verification-7.md)设备仍未连接、ready=false；未启动原版/模拟器/Mac。旧归档APK/OBB/blob及真实PACKAGES流本轮重核一致；460.9私有归档沿用第五轮核验，未替换基线。新增清单属于开发验证，不能把它或工具存在当原版/发行通过。证据在`build/audit/20261113T121845Z-verification7/`。

## 当前配置与工具

先执行 `. ./tools/dev/Enter-DevEnvironment.ps1`。本地配置 `C:/Users/xiemu/.codex/tools/pvz-shuttle/environment.json` 不在Git；结构样例为 `tools/dev/environment.example.json`，跨机用`PVZ_DEV_CONFIG`指向新的配置。

| 工具 | 当前位置 / 状态 |
| --- | --- |
| MSVC/CMake | VS2022 BuildTools，MSVC19.44；CMake3.31.6，入口脚本提供PATH |
| Python3.12.14 | `C:/Users/xiemu/.dsh/dsh-runtimes/dsh-next-primary-runtime/dependencies/python/python.exe` |
| ADB37.0.1 | `C:/Users/xiemu/.codex/tools/pvz-shuttle/android/platform-tools/adb.exe` |
| 雷电14.0.34.1 | `C:/leidian/LDPlayer14/ldconsole.exe`，实例0，serial `emulator-5554` |
| Craft0.6.0 | `C:/Program Files/Craft Anything/craft-anything-cli.exe` |
| Ghidra12.1.4 | `C:/Users/xiemu/AppData/Local/Programs/ghidra_12.1.4_PUBLIC` |
| JDK21 | `C:/Users/xiemu/AppData/Local/Programs/jdk-21` |
| JADX/Apktool | Craft管理的JADX1.5.6、Apktool3.0.3，已有配置 |
| ProcDump12.02 | `C:/Users/xiemu/.codex/tools/pvz-shuttle/procdump/procdump64.exe` |
| CDB10.0.26100.7705 | `C:/Users/xiemu/.codex/tools/pvz-shuttle/debugger/Windows Kits/10/Debuggers/x64/cdb.exe` |
| GitHub CLI | 已在PATH；是否有当前账号/仓库工作流权限需实际读取验证，不能从安装状态推断 |
| 音频/发行额外工具 | FFmpeg/loopback采集、vgmstream、Inno编译器、签名/公证凭据需在相关阶段核实；当前PATH未发现某工具不证明整台机器未安装 |

雷电为Android14、1600×900、240dpi，宿主x86_64通过`libhoudini.so`运行ARM64 APK。此环境能观察流程，不自动证明ARM64真机精确计时。

## 固定输入与指纹

| 输入 | 路径 / SHA256 |
| --- | --- |
| APK | `D:/OneDrive/文档/pvz_shuttle/PvZ 2 SHUTTLE v26.10.1.apk`，48005393字节；`0b7a281f4a61a1c5b98b8e91a6ec237ca687a0aadd16b7057b1cbb0bf5d20adf` |
| OBB | 同目录`main.460.com.ea.game.pvz2_shu.obb`，2095579136字节；`b0173af535fd0b596f2b928ff43f755482cc2b1498136d12c20f5405cf28f371` |
| APK基库libPVZ2.so | 42730120字节；`3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944` |
| APK内libczProject.so | 4935656字节；`f5fd73dd832a9eae1c669dc711c5220d4bd0299e5adda6b96e9e08a37dd6e522` |
| 外置核心460.9 | 5375824字节；`d27b48d848f6552500eab05b46694c515548a4ff442211f03a590a2f3f3b8bf9` |
| 外置核心460.10 | 5376848字节；`fda2f09c404ae27e340af11de9ad8e374a47b24cc43f01a814940c8c4b4f272c` |
| 解压PACKAGES流 | `docs/evidence/obb/composite-shell.bin`，23191552字节；`1811fffebf2a2d894cb55801e63228429c844eab1a0c02e5ebeff66e31dc1140`，2116文档 |

完整版本分组在`docs/evidence/reference-builds.json`。APK一致不代表外置核心一致。归档输入的数据记录460.1；第三轮设备已观察460.9和新OBB，旧“增量未应用”只属于历史状态。

Android包名`com.ea.game.pvz2_shu`；启动器activity `per.SmallPeaShota.PVZ2Home.HomeActivity`，游戏activity `com.popcap.PvZ2.PvZ2GameActivity`。

历史上观察到过**游戏主菜单**：教程拾币后等待期间关卡正常失败，已选择“退出到菜单”。该历史档案不是未操作新档，出生年月已由用户填写，也没有清档或还原。接手后先重读foreground与截图，再操作；不要在未确认画面时直接复用旧金币/按钮坐标。这个最后观察状态不是对未来设备状态的保证。

```text
/sdcard/Android/obb/com.ea.game.pvz2_shu/main.460.com.ea.game.pvz2_shu.obb
/sdcard/Android/data/com.ea.game.pvz2_shu/files/current_ver.txt
/sdcard/Android/data/com.ea.game.pvz2_shu/files/libczProject.so
/sdcard/Android/data/com.ea.game.pvz2_shu/files/No_Backup/pp.dat
/storage/emulated/0/SHUTTLEBackup/pp.dat
```

## 私有证据位置

下列内容不会随clone自动到位；接手时先检查存在性/摘要，不打印完整个人字段值，不公开上传。

| 内容 | 本地位置 |
| --- | --- |
| 首份Android备份 | `build/reference-saves/20261112-existing-profile/pp.dat`，1088字节，SHA`fc210e834b68e33d6a237414c8c0b521a0efeec6a16c6cafc68b173d8414b3b1` |
| 拾币前 | `build/reference-saves/20261112-coin-before/pp.dat`，1099字节，SHA`028bce989281e8c596390caa4913426d09b7926f2a61507803e5234683330069` |
| 拾币后 | `build/reference-saves/20261112-coin-after-live/pp.dat`，1100字节，SHA`2f8a9af849f8b124df3a34fe3ed0f47ca0ddc0d9a6c25b4fb163f0bdbdec0502` |
| 私人全值差分 | `build/reference-saves/coin-diff-private-20261112.json`；公开摘要为`docs/evidence/android-coin-sample.json` |
| 460.10主菜单/导航 | `build/reference/20261112T110558Z-core46010-main-menu-60899c8f/` |
| 460.10拾币15秒 | `build/reference/20261112T111956Z-core46010-coin-pickup-83a6defc/` |
| 460.9游戏样本 | `build/reference/20261111T114818Z-rendered-gameplay-0e12d0c4/`，不混用时间/地址结论 |
| 新核心文件/早期组合 | `build/environment/active-core-20261112.so`；`build/reference/20261112T002314Z-post-update-20261112-6e2c3f9d/` |
| 原始角色全数据 | `build/identity-catalog/identities.json`；脱敏结构/来源待办见本目录scope-backlog |
| Ghidra字段反编译 | `build/verification-to-release/playerinfo-member-registration-20261112.txt`及`playerinfo-source.json` |
| 本次基库字段采集脚本 | `build/verification-to-release/ProbePlayerInfoMethods.java`、`ProbePlayerInfoPointers.java`，必须和对应反编译/基库身份一起保存 |
| 独立RTON解码器 | `D:/OneDrive/文档/pvz_shuttle/work/deps/pyvz2-main/OBBEdit/libraries/pyvz2rton.py`，仅离线交叉验证，不复制为发行依赖 |
| 独立包导出 | `D:/OneDrive/文档/pvz_shuttle/work/obb_packages`；使用前验证与当前解码器及原包一致 |
| 基库Ghidra工程及历史取证 | `D:/Temp/User/pvz-shuttle-apk-parity/PvZShuttleParity.gpr`和同目录日志/脚本 |
| 新核心Ghidra工程 | `D:/Temp/User/pvz-shuttle-apk-parity/active-cores/shuttle-core-fda2f09c404a`；导入保存，自动分析超时，属于部分分析 |
| 首次故障/回归 | `build/environment/status-desktop-ctest.log`、`final-native-20261112-ctest.log`、`final-desktop-20261112-ctest.log`及`build/dumps/` |
| 当前接手前源码快照 | `build/verification-to-release/before/`，只覆盖当时选取的关键文件，不是整个工作区备份 |

Ghidra工程路径不能包含`.codex`这样的隐藏目录；放到上表非隐藏路径。基库PlayerInfo的imagebase为0x100000，RVA链为RTTI27fae20→vtable27fac88→getclass1bee5ac→registrar1bee64c→成员回调1bf2560。**只对上述基库SHA成立。**

## 可复跑命令

```powershell
. ./tools/dev/Enter-DevEnvironment.ps1
python tools/dev/check_environment.py --verify-obb
python tools/dev/start_reference.py
python tools/dev/capture_reference.py --label '<真实场景名称>' --context '<场景JSON>' --record-seconds 30 --verify-obb
python tools/obb/compare_rton.py --report build/<本次目录>/python-rton-compare.json
./build/native/Release/PvZ2SHUTTLE.exe --audit-android-save '<私人pp.dat路径>'
```

场景JSON要写实际界面/关卡ID、等级、难度、装扮、输入、测试档来源、联网状态。未知填`unrecorded`；“你的房子－第5天”的内部ID仍需查明。`screenrecord`不带音频，采集complete只代表文件收集完成，仍要检查实际画面及foreground。

独立解码器不在默认本机路径时，给`compare_rton.py`补`--independent-dir <含pyvz2rton.py的目录>`。现有字段提取复跑：

```powershell
python tools/dev/playerinfo_fields.py --code build/verification-to-release/playerinfo-member-registration-20261112.txt --binary build/environment/apk-libPVZ2.so --source build/verification-to-release/playerinfo-source.json --schema build/reference-saves/20261112-existing-profile/schema.json --out build/<本次目录>/fields.json --report build/<本次目录>/fields.md
```

反编译文本/来源manifest缺失时，先按已保存脚本和RVA在正确基库工程重新采集，核验新摘要；不要随意改manifest来绕过指纹。Ghidra工程缺失时可从匹配ELF重新导入非隐藏路径，恢复取证脚本后按RVA重采。跨机或换工具版本产生不同文本要建立新证据，不能冒充旧样本。

```powershell
python tools/dev/run_with_dump.py --exe '<匹配PDB的测试程序>' --timeout 300 --analyze -- <该程序参数>
```

这返回ProcDump退出码，不能直接当目标程序退出码；成功生成dump可能返回1。超时后核对目标是否还在运行。不注册全局事后调试器，不把无dump/重跑成功当历史根因修复。

## 数据再生成的顺序

只有修改了解码/来源链才重新生成。先输出到本次独立目录并核对差异，最后替换正式sidecar；不得用旧生成器覆盖已修复数据。

1. RTON语义用例、两套离线工具单测、2116文档独立比较。
2. `tools/obb/level_requirements.py --out <临时requirements.json> --report <临时报告>`：须有匹配OBB和作用域归档路径。
3. 对来源/字段差异逐项解释后再替换`content/native/level_requirements.json`；仅解析器摘要变化时断言其余记录相同。
4. `tools/generate_railcarts.py`；`tools/obb/actor_identities.py`；Boss/罐子生成器未完成无损修复前，先审查再运行。
5. 适用的native/desktop构建、CTest、`--audit-levels`和状态摘要。每个生成物保存blob、decoder、生成器摘要。

## 跨机交接的四份材料

1. 审阅后的源代码和元数据（包括本轮未跟踪实现），按职责提交或私下传工作区；不假设旧HEAD包含当前成果。
2. 匹配原包及有权使用的本地素材，附指纹；当前Git源码不等于素材齐全。
3. 需要的私人测试档/录像/反编译证据私下单独传递，或者给出完整重采流程；不交凭据到源码。
4. 新机器的工具配置、平台能力和复验日志；本机绝对路径、Android serial或缓存构建目录不能原样照搬。

## 第三轮参考漂移与旧归档波次复跑

设备新组OBB已归档至`build/audit/20261113T031213Z-verification3/reference-device-4609/main.460.com.ea.game.pvz2_shu.obb`，SHA见漂移JSON，未替换固定输入。本地旧blob/OBB继续用于现有离线回归；当前设备新组尚未导出/核对新blob。P01.1先隔离并控制启动器更新再采样，不自动回滚用户档。

波次生成器现在要求两个pins。下面只对**已核实的旧460.1归档**适用，不能把设备新文件自行算hash后冒充旧组：

```powershell
$env:PVZ_WAVE_BLOB_SHA256 = '1811fffebf2a2d894cb55801e63228429c844eab1a0c02e5ebeff66e31dc1140'
$env:PVZ_WAVE_DECODER_SHA256 = '0182f7e82ef4e7f9b4e2d33964d6af15943a48f00aad2f86f3b5d93ff75fa33a'
python tools/obb/wave_layouts.py --out build/<本次目录>/waves.json --report build/<本次目录>/waves.md
```

两pins匹配仍不代表入口/OBB绑定正确，Task4负例继续开放。当前缺的是参考隔离/组别签收、实际原字段消费、Mac同提交运行及真实存档失败证据，不是重装已有ADB/Craft/Ghidra。

新OBB归档SHA匹配后，本轮已force-stop启动器，未清数据。模拟器保持在线；下一次启动前执行P01.1参考隔离门槛。

第四轮日志在`build/audit/20261113T053228Z-verification4/`；只读检查仍因旧460.1基线与设备460.9不符而ready=false，本轮未启动原版。不要为通过环境检查改写基线。
