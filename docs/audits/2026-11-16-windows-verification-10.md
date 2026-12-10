# 2026-11-16 第十轮Windows验证与新计划

> **历史第十轮记录：** 当前以[第十一轮报告](2026-11-16-windows-verification-11.md)及[新计划](../superpowers/plans/2026-11-16-windows-validation-followup-11.md)为准。默认编码和stage已测边界、full基本参数与显式scope子项已修；ZIP输出/逐ID定位/完整源边仍open，设备现已在线但参考组不符。下方结果保留原日期边界。

**新代码已修复裸相对路径、列清单optional缺失和回放/能力合同的读取旁路。核心29/29、Windows桌面38/38、OBB94/94通过；dev缺省21/23，2项编码错误，不能报告全绿。** 开发ZIP/Setup再次编译且打包无参一帧通过；未执行安装、真实互动或原版整关验收。

审计`20261116T134518Z-verification10-windows`，北京时间2026-11-16 21:45开始。对比第九轮19项变动、1项新增测试，122项源码/输入指纹保存；HEAD仍abcca37、未提交工作树。本次仅审核/验证/更新文档，没有修产品代码。

[机器记录](2026-11-16-windows-verification-10.json) · [当前第十轮计划](../superpowers/plans/2026-11-16-windows-validation-followup-10.md) · [完整未完范围](../handoff/windows-remaining-2026-11-16.md) · [81包执行图](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)。原始日志、隔离副本和包在`build/audit/20261116T134518Z-verification10-windows/`，不随clone自动传递。

| 核验 | 本轮实际结果 | 边界 |
| --- | --- | --- |
| 全新核心/桌面构建和CTest | 29/29（132.79秒）、38/38（143.65秒） | 保留旧对象/包证据，未复用旧对象 |
| OBB/RTON | 94/94、6/6 | 来源单测默认未传OBB/entries，不自动覆盖full分支 |
| 开发工具 | **21/23，2 errors** | 首次失败保留；UTF8专项5/5另记 |
| 相对/绝对路径 | content、./content、绝对路径均exit0 | W9-01关闭 |
| 缺inventory/改level/缺plantfood | 全部拒绝 | W9-02具体缺表关闭；fixture不授机制 |
| 原字段/生成一致 | 1809源记录、4500sun+4500manifest字段独立匹配，表/ledger/manifest重生成一致 | 正例不代替错误身份拒绝 |
| 完整参数来源重建 | 真实OBB/entries：1809项、900候选，errors=[] | 仍有路径/起点/slot/账本边界；不是原版行为比较 |
| 关卡成熟度 | parsed1809/initializable1797/mechanism0/compared0 | 5内部implemented/4partial/1data_only/105unimplemented |
| 新开发包 | stage2662文件，ZIP约7.55MB/Setup约6.26MB；EXE与Release相同、中文路径不同cwd无参smoke过 | Setup未执行；default选择curated开发关，不是原版整关 |

波次表和来源账本本轮临时重生成后均与正式文件一致，未替换正式文件，也不代表原版行为验收。

来源分类调整为898 resolved/546 no_dropper_declared/226 unresolved/139 ambiguous，第九轮898/128/764/19计数不再适用于当前表。正例用真实目录重建后与新表一致，仍使用共享图算法，不是独立APK验收。参考设备仍未连接，原版未启动，Windows范围/用户暂缓项不变。

## 关闭的具体子项

- normalizeRoot先绝对化，裸content不再因空parent失败。
- 预检非level运行表存在，删plantfood不再静默略过；fixture显式选择且机制不通过。
- replay由catalog.firstBattleLevel取得已核curated配置，capabilities从review.read字节解析。只关闭字节旁路，未证明开发关与真实APK关一致。
- 真实OBB分支会重建四态/候选/链摘要，拒绝同步改activation与False替0；payload消费长度检查已加入。
- stage新guard能拒绝驱动根、仓库根、源码与仓库外目标；它还不是完整删除边界。

## 未关闭的实测问题

**W10-01/P2：测试编码。** test_stage_guard.py用subprocess text=True未指定编码，cp936父进程按GBK读pwsh的UTF8错误输出，先UnicodeDecodeError后stderr为None引发拼接TypeError。原始字节捕获证明guard返回1且UTF8可正确解码；`-X utf8`专项5/5通过，只用于定因，不能覆盖缺省21/23。

**W10-02/P1：stage守卫仍可删非独立目录。** 纯AST提取Resolve-StageDir后只调用函数，repo/build、build/desktop及本次pwsh下build/*都被接受；脚本随后Remove-Item未用LiteralPath。归档探针使用pwsh 7.6.9，不推断PowerShell5.1的通配符行为。没有执行这些删除。需拒根/BuildDir重叠/通配符、验证真实路径与reparse边界，Zip也不应覆盖输入。驱动根等拒绝子项保留，不关闭整个W9-04。

**W10-03/P2：完整来源验证仍有弱入口与身份缺口。** 完整真实1809正例通过；从真实数据抽取单项隔离：无OBB时双假activation/False替0仍无错误，有OBB时拒绝；即使有OBB，manifest假archive_path、正确activation哈希配任意非空假declared仍无错误。缺entries跳过全ID，CLI两项仍可选。源码审阅另发现slot长度来自自报、ID与document起点未独立绑定；本报告不宣称已归档这两项的反例实测。

archive_paths丢弃目录解压流摘要，未绑定当前blob；重建起点来自manifest.document，entries只核ID集合；ledger.declared未逐边核对和重算自身摘要。新full重建是有效增强，但不关闭完整来源证明。

**W10-04/P2：明确不存在scope仍stem兜底。** 真实PackageGraph在两份合成文档上把`RTID(X@DOES/NOT/EXIST/KNOWN.RTON)`错误解析到PACKAGES/KNOWN.RTON。显式路径须精确匹配，不能退回同名stem。未知不同alias边、缺owner/target定位与resolved中间边仍使activation不是完整源路径摘要，继续开放。

## 后续计划与项目边界

先修dev编码和stage纯函数边界，再强制来源full/partial合同、真实目录/blob/entry身份与逐边账本，修明确scope和波次源链；真实Windows安装/互动验收独立推进。P01参考隔离后闭合所选入口/演员/模块/资源，做P04/P05第一份完整原版样板，再逐族推广P06–P13，最后同提交Windows交付。

未完范围仍包括核心确定性、原版资源/PAM/音频、115类机制与1743身份、全部模式/Boss、长期档案/迁移与真实存档故障、24产品流程、九类联网、全量回放/组合/性能和干净Win10/11安装升级卸载。内部回归与开发包都不能提高原版compared。新版计划保留Task1–8和81稳定ID，取消旧已过问题的重复实施。

全树`git diff --check`另报`CHANGELOG.md:216: new blank line at EOF.`；本轮未改该文件。已修改的tracked文档范围检查通过，完整工作树检查仍保留非零结果。
