# Windows Reimagined 正式发布框架

**目标**　交付可在 Windows 10／11 x64 独立安装的正式版，覆盖战役、独立玩法、存档、奖励和离线音视频体验。

**当前基线**　战役累计 1,809 / 1,809 关具有胜利证据。本轮剩余的 24 关已全部通关，奖励箱变更涉及的 22 个往期关卡已复验。Windows 构建通过 58 项原生测试。 [战役总台账](../../../outputs/reimagined-campaign-close-24-2026-12-08/1809关逐关复核.csv) · [本轮复测](../../../outputs/reimagined-campaign-close-24-2026-12-08/战役续测记录.md)

**验收顺序**　先推进各阶段的自动回归和候选包准备。各阶段未完成的人工条目集中到候选包出炉后、正式发布前执行，沿用原有通过标准。

## 架构与交付顺序

| 层级 | 当前入口 | 发布前核对 |
| --- | --- | --- |
| 关卡与内容 | `content/`、`native/generated/` | 关卡脚本、波次、卡组与资源版本可追溯，关卡及资源清单和发行构建一致 |
| 战斗与独立玩法 | `native/src/engine/`、`native/src/standalone_arcade.cpp`、`native/src/bloom_circuit.cpp` | 保护、首领阶段、独立玩法结算及失败后重开 |
| 游戏流程与存档 | `native/src/flow.cpp`、`native/src/game_loop.cpp`、`native/src/progress.cpp` | 选世界、选关、战斗、结算、继续与回档的完整路径 |
| 界面与资源 | `native/src/battle_view.cpp`、`content/visuals/`、`packaging/audio/` | 战斗可读性、动作和过渡、文本对齐、中文字体、随包音频 |
| 构建与封装 | `native/CMakeLists.txt`、`tools/build_native.ps1`、`tools/package_windows_release.ps1` | 构建版本与安装包一致，安装包、便携包及 SHA-256 均可独立验证 |

```mermaid
flowchart TD
    A["战役胜利证据齐全"] --> B["战役与独立玩法自动回归"]
    B --> C["存档、奖励和长线流程自动回归"]
    C --> D["美术、界面与随包音频自动核验"]
    D --> E["构建 Windows 候选包"]
    E --> F["集中人工验收与安装验证"]
    F --> G["发布说明、安装包、校验文件"]
    G --> H["发行后回归与回退"]
```

## 第一阶段　正常资源下的战役与独立玩法

2026-12-08 首轮复测已进入本阶段。16 个固定跑法样本与上轮逐项一致。重点五关完成了零战斗道具诊断，常规战役进度下的难度验收仍待完成。 [本轮验收记录](../../../outputs/reimagined-windows-release-stage1-2026-12-08/第一阶段复测记录.md)

- [ ] 先复测恐龙 39、前院 155、白兔赤乌 7 和金雀花王朝 37。当前四关分别消耗 555 次电击、493 次电击和 6 次凝冰、379 次电击、374 次电击和 17 次凝冰。用正常战役进度积累的卡组与补给重新核对末波压力，并记录所需金币、出牌时机和受伤来源。
- [ ] 复测失落之城 65。现有胜利保住 5/5 株目标，使用了 300 次凝冰、35 次强风和 34 次电击。优先检查清地形后墙、抛射和掩护的布防窗口，以及目标失守时的来源提示。
- [x] 用同一 Windows 构建复跑奖励箱、空袭、重甲、首领和传送带样本。 [复跑报告](../../../outputs/reimagined-windows-release-stage1-2026-12-08/courier-regression/report.json)
- [ ] 关卡调整后保留前一版样本，重跑受影响关卡和既有极限关回放。 [末波与保护条件核验](../../../outputs/reimagined-campaign-close-24-2026-12-08/回放证据/末波与保护条件核验.json)
- [ ] 按玩法逐项检查独立小游戏的开始、操作、计分、胜负、退出和续玩。正常资源试打通过后冻结战役数据和独立玩法规则。

## 第二阶段　存档、经济与长线流程

- [x] 自动覆盖新档导航、结算写回、继续、放弃和失败重试，复核胜利奖励回执及存档恢复。使用独立副本核验 PC 进度读写、商店扣款、世界解锁与真实 Android 导入。 [第二阶段记录](../../../outputs/reimagined-windows-release-stage2-2026-12-09/第二阶段验收记录.md)
- [x] 跑存档、经济和长线流程测试，覆盖成就、每日挑战、商店、花园、重复领奖和跨日逻辑。 [自动回归](../../../outputs/reimagined-windows-release-stage2-2026-12-09/存档经济回归.log)
- [ ] 最终人工验收用全新 Windows 进度走完主菜单、地图、选关、结算、领奖、返回和继续，并逐个检查成就、每日挑战、商店和花园的操作与反馈。用测试副本对照世界解锁、星级、卡组、植物等级、货币和设置。
- [ ] 对照存档迁移报告与结算回执。候选版的存档读取、写回和回档都通过后，冻结存档版本和奖励字段。 [原生开发与导入说明](../../../native/README.md)

## 第三阶段　界面、美术、动作与声音

- [x] 在封装暂存目录自动渲染主界面、地图、选关、战斗、商店、图鉴、设置和结算。复跑 26 个世界、8 种入口的 99 个样本，保留开场、混战、首领过渡、爆炸、飞行命中、阳光、手推车和结算的代表帧。 [第三阶段核验](../../../outputs/reimagined-windows-release-stage3-2026-12-09/第三阶段核验记录.md)
- [x] 验证随包音频全量解码、世界曲目映射、实际音频设备的音乐切换和静音，以及音量持久化和随包中文字体。 [封装音频审计](../../../outputs/reimagined-windows-release-stage3-2026-12-09/封装音频审计.json) · [场景与音乐切换](../../../outputs/reimagined-windows-release-stage3-2026-12-09/动作与音乐切换.json)
- [ ] 用安装包和便携包各做一次最终人工验收。检查实机缩放、全屏、键鼠和返回路线，逐段观察挂点、朝向、遮挡、动画速度和提示清晰度，听测主题切换、音效与静音，再启动核对持久化设置和中文字体。

## 第四阶段　Windows 候选包

2026-12-09 已构建 Windows x64 候选版 `0.3.0-rc.1`。候选提交为 `a4e61dfb72b602619759c80eec78bb44f25ec5b0`，内容指纹及封装校验值随包保存。便携包已完成独立离线启动、战斗结算与重启读档的自动冒烟，干净测试账户和人工验收条目继续保留。 [候选包构建记录](../../../outputs/reimagined-windows-0.3.0-rc.1-2026-12-09/候选包构建与发布记录.md) · [构建清单](../../../dist/reimagined-0.3.0-rc.1/BUILD-MANIFEST.json)

- [x] 确定发布版本号、候选提交和内容指纹。Windows 版本由 `native/CMakeLists.txt` 提供。同步更新 README、更新记录、已知问题和存档迁移说明。
- [x] 在独立构建目录执行内容和原生回归，再用同一 Release 构建封装安装包、便携 ZIP 和 SHA-256 文件。 [构建脚本](../../../tools/build_native.ps1) · [完整检查](../../../tools/check_all.ps1) · [Windows 封装脚本](../../../tools/package_windows_release.ps1)

```powershell
pwsh -File tools/check_all.ps1
pwsh -File tools/build_native.ps1 -Configuration Release -BuildDir build/release-candidate
ctest --test-dir build/release-candidate -C Release --output-on-failure
pwsh -File tools/package_windows_release.ps1 -BuildDirectory build/release-candidate
```

- [ ] 在干净的 Windows 测试账户分别验证新装、从预览版升级、卸载后重装、便携包离线启动，以及长路径和中文路径。每个包完成一场实际战斗并重启回读结算。保存候选包校验值与测试结果。

## 第五阶段　正式发布与回退

2026-12-09 已将 `v0.3.0-rc.1` 作为 GitHub 预发布公开，发行页附安装包、便携 ZIP、SHA-256、构建清单和存档迁移说明。第五阶段的正式发布条目在最终人工验收后执行。 [GitHub 预发布](https://github.com/MosesMuxiXie/pvz2-shuttle-reimagined/releases/tag/v0.3.0-rc.1)

- [ ] 将通过验收的同一提交打上 Windows 版本标签。GitHub 发行条目附上安装包、便携包、校验文件、更新说明和现有存档迁移提示。
- [ ] 从发行页重新下载两种包，验证哈希和首次启动。保留前一版安装包及连续验证用的测试存档副本。
- [ ] 发布后先复查启动崩溃、进度读写和无法结算的问题。发现影响通关或存档的问题时，保留故障样本，确认可用旧包及兼容存档，再从候选版本修复并复跑对应验收。
