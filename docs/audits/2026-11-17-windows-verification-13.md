# 2026-11-17 第十三轮Windows/data460.9复核

**未发现第十二轮之后的新实现。** HEAD仍abcca37，130项已跟踪源码/数据/构建输入逐字节相同，无新增或缺失；现有未提交树保留。本轮没有重编译、重打包或修改产品代码，完成针对性复核并调整执行交接。

[机器记录](2026-11-17-windows-verification-13.json) · [新实施计划](../superpowers/plans/2026-11-17-windows-validation-followup-13.md) · [第十二轮全量证据](2026-11-17-windows-verification-12.md) · [全部未完成范围](../handoff/windows-remaining-2026-11-16.md)。本轮证据`build/audit/20261117T021411Z-verification13-data4609-windows/`不随clone传递。

| 项目 | 本轮实际执行 | 边界 |
| --- | --- | --- |
| 核心内容/信任/初始化回归 | 7/7，61.07秒 | 复用第十二轮构建；不是新全套或新编译 |
| 桌面启动/安装布局/帧检查 | 4/4，9.4秒 | 复用既有构建；未执行Setup |
| 开发工具 | 46/46，41.501秒 | 缺省编码；无skip |
| 基础RTON / artifact | 6/6；1832文件清单检查通过 | OBB115项全量不重复跑 |
| 原始460.9环境 | ready=true，完整OBB SHA/data/core匹配 | 未启动/操作原版或改配置/玩家档；隔离仍待完成 |
| 实际来源正例/协调反例 | 原始1809条full通过；同步改3文件仍complete=true | 已在本轮临时副本复现可信锚缺口 |
| ZIP路径 | 两版PowerShell均重现缺失parent链接及祖先重叠被接受 | 只执行验证函数，不实删/压缩危险目标 |
| 既有开发包 | ZIP/Setup SHA与第十二轮一致，ZIP中EXE与stage一致；不同cwd无参一帧重新通过 | 本轮无新包；未安装/真实互动/干净系统验收 |

上轮完整结果核心29/29、桌面38/38、OBB115/115是**第十二轮证据**，不记成本轮新跑。原始blob/decoder未变，2116独立解码结果仍沿用基线切换记录。

## 问题和完成状态均未改变

- W12-01：ZIP经过junction且中间parent不存在仍允许；Zip为stage/build祖先也允许，两版shell再次复现。
- W12-02：真实1809条输入里，入口表/manifest/ledger同步互换beach_1与beach_10，原OBB/blob不变仍full通过，本轮再次复现。
- W12-03：已知Dropper加Other@NoSuchNamespace仍resolved，本轮再次复现；不同alias不能自动排除类型未知的声明。
- W12-04：缺失OBB抛FileNotFoundError仍沿用第十二轮实测，源码未变，本轮没有重复该I/O反例。
- W12-05：active-reference.content的inventory/source_manifest选择时摘要仍不同于工作树，本轮再次核对；原始460.9身份没有变化。

没有新关闭项或新缺陷编号。parsed1809/initializable1797/mechanism0/compared0不变；115模块仍5 implemented/4 partial/1 data_only/105 unimplemented。既有开发包与内部测试不授原版整关签收。

## 计划调整

下一批直接执行Task7剩余路径修复，再执行Task3可信入口摘要、派生内容记录与未知/异常合同。把现有负例转成正式RED→GREEN，不重新选引擎或重写已过路径。P01隔离和P04资源独立推进，所选切片闭合后完成第一份完整原版样板，再按P06–P13推广全部内容，最后P14实际Windows安装/升级/卸载签收。

新计划沿用Task1–8和81稳定工作包、12类未完成范围。下次若实现输入仍未变化，继续明确标注“复核”，不能按审核轮数累计实现进度；有变更时按受影响范围回归，再做阶段退出验证。

全树`git diff --check`仍报CHANGELOG末尾空行，本轮未改该文件；本轮修改的tracked文档范围检查通过，产品缺口不因此关闭。
