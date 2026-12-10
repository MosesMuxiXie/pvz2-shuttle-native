# 第十八轮 批次 4：原创可玩样板

计划：`docs/superpowers/plans/2026-11-18-windows-native-followup.md` §4。

## 交付

- 原创关卡 `content/original/original_yard_1.json`：三波四只僵尸、三条车道、开局 400 阳光、四张卡（向日葵 50 / 豌豆 100 / 坚果 50 / 土豆雷 25）。它放在 `content/original/` 的独立目录，`Catalog::originalLevels` 单独装载，导入语料仍然是 1809 关，`entries.size()==levels.size()` 不变。
- `decideStart` 对原创关卡返回 `supported`、`document -1`、`archivePath local:content/original/original_yard_1.json`、空理由：启动合同对自有内容和导入内容用同一条路径判断。
- 桌面入口 `--play-level-smoke content original_yard_1` 走真实窗口路径与卡槽输入，`original_level_frame` 通过；帧 `build/audit/verification18/original_yard_1.png`（1280x720，四张卡、SUN 125、WAVE 0/4 的占位棋盘）。
- 结算接了已验证的存档事务：`original_settlement` 用脚本打赢这一关（三株向日葵、三株豌豆的顺序），胜利写入 `frontyard:900` 一次；重复提交键数不变；只读存档被拒绝且字节不变；失败后重试从开局状态开始（tick 0、阳光回到开局值、没有继承植物）。

## 未完成（仍是 §4 与 §5 的真实缺口）

- 缩放留黑处误触、焦点切换后不跳时间、暂停期间无游戏动作：这三项要在真实窗口里点，本轮只在 headless 与 dummy 驱动下验证了渲染与输入映射，没有真人窗口会话，故第 2 项保持未勾选。
- 关卡美术仍是占位（纯色棋盘、方块小车、无贴图卡面），与原创关卡配套的动画和音频尚未接入。

## 验证

| 套件 | 结果 | 用时 |
| --- | --- | --- |
| 核心 | 33/33 通过 | 92.87 s |
| 桌面 | 43/43 通过 | 128.16 s |

`original_sample`：`level=original_yard_1 waves=3 tick=1200 events=6 corpus=1809`；`artifacts.py --check`：`1833 files match`（25 个角色，新增 `original_levels`）。

## 变更文件

| 文件 | 字节 |
| --- | --- |
| `content/original/original_yard_1.json` | 937 |
| `content/native/artifacts.json` | 327656 |
| `native/src/canonical_sources.hpp` | 556 |
| `native/src/catalog.cpp` | 80693 |
| `native/src/catalog.hpp` | 10473 |
| `native/src/main.cpp` | 18335 |
| `native/src/replay.cpp` | 6663 |
| `native/src/battle_screen.cpp` | 27970 |
| `native/tests/original_sample_test.cpp` | 6304 |
| `native/tests/original_settlement_test.cpp` | 7433 |
| `native/CMakeLists.txt` | 20134 |
| `tools/obb/artifacts.py` | 5807 |

签名报告：`docs/audits/2026-11-18-original-sample-0e133c74f86b.json`（sha256 `0e133c74f86b74bd5bf532a73f0002268c8d9d4f42ee01168d453d8a43dd6cfb`）。
