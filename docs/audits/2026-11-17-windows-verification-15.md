# 2026-11-17 第十五轮Windows/data460.9验证

**确认有真实C++和来源工具进展，完整复刻仍未通过首个原版样板。** 对比第十四轮，17项既有输入变化，新增1个C++测试和4份实现/归因/对照材料；共139项主输入与51项采集指纹。HEAD仍abcca37，当前工作区实现未提交。本轮只生成验证证据、审阅包和交接文档，没有修产品代码。

[机器记录](2026-11-17-windows-verification-15.json) · [新实施计划](../superpowers/plans/2026-11-17-windows-validation-followup-15.md) · [完整剩余矩阵](../handoff/windows-remaining-2026-11-16.md)。此前[Task3自报](2026-11-17-windows-followup-14-batch-a.md)“7项全部关闭”和[差异记录](2026-11-17-compared-frontyard-5.json)的资格以本轮实测裁定。证据目录`build/audit/20261117T052801Z-verification15-data4609-windows/`及原始build/reference/recon材料不随clone传递。

| 检查 | 本轮实际结果 | 边界 |
| --- | --- | --- |
| 干净新构建核心全套 | 30/30，309.31秒 | MSVC19.44，新目录configure/build，不复用第十二轮二进制 |
| 干净新构建桌面全套 | 39/39，212.89秒 | 新SDL构建及当前编译锚；无真实玩家互动签收 |
| OBB工具全套 | 149/149，806.053秒 | 无skip；额外探针仍发现测试未覆盖合同 |
| 开发工具全套 | 49/49，50.032秒 | 无skip，builder源码未变 |
| RTON/artifact/版本工具 | 6/6，1832文件匹配；版本工具自身errors0/warnings0 | 版本工具通过不代表本轮独立反例消失 |
| 真实full来源 | 1809入口/900dropper complete=true | 独立可信pin；缺pin/协调交换仍拒绝 |
| 指定关卡实跑 | frontyard_5事实和smoke通过；missing/unplayable非0且不回退 | 原型allowed伴随approximations，不是机制完成 |
| Windows开发包 | 本轮新ZIP/Setup编译；stage、ZIP、构建EXE一致，无参dummy帧通过 | 未执行Setup，未做干净Win10/11实际安装/互动/升级卸载 |
| 原版环境 | 克隆5556完整OBB/data/core匹配，ready=true | 本轮只读核身份，没有操作模拟器UI或改玩家档；更新冻结仍未证 |

构建前仅在子进程清理大小写重复代理环境变量，并禁用MSBuild节点复用；未改持久系统配置。构建/测试有资源并行竞争，耗时不作为性能比较。构建存在编译编码警告，成功结果不等于零警告。

## 已证实的进展

- `decideStart`和`--start-contract/--battle-facts/--play-level/--play-level-smoke`已实现；真实按ID构造Battle，missing和不可初始化入口不会退回默认关。本轮不再把“缺指定关卡通道”列为待开发。独立审阅未找到新的实质入口绕过；untrusted负fixture覆盖仍可补。
- 生成/重建共享类型表；原未声明Ghost反例两边均ambiguous，已知非太阳类型正例两边resolved。与冻结的第十四轮太阳表比对：48行只变status，其中38 resolved→ambiguous、10 ambiguous→unresolved；当前860/546/236/167。条数变化有解释，不是原始APK/OBB变更。
- manifest根数组、null行、计数字符串与坏RTON等旧反例现在结构化拒绝；版本记录开始拒绝错误reference、缺报告、错误输出摘要等。选择时快照未被重签，原始组维持APK460/data460.9/core460.10。
- 新增原版地图和选卡静帧以及原生指定关卡调试帧，可用于后续取证和表现差异定位。它们还不能证明完整导航或同入口身份。

## 独立复现的剩余问题

1. **W12-03/P2：wrapper语义仍错误。** 一个Direct太阳对象加两个同名ModuleWrapper，后两者分别包另一太阳。图正确报告wrapper歧义，当前status_of却排除其非Sun直接类型，返回resolved；删除一个wrapper后能遍历出两个太阳反而ambiguous。直接class非太阳不能证明传递链无太阳。父任务与独立审阅均复现，见`review-supplement.json`。
2. **W12-04/P2：schema仍不完整。** manifest首行id=[]实测TypeError，不能产出JSON；审阅另复现candidates=[null]的AttributeError。只核必填和计数没有覆盖后续索引/路径/候选操作。
3. **W12-05/P2：报告输入和报告身份未核。** 复制实际归因报告，把inputs全换0摘要或不存在路径/非SHA，check仍errors0/warnings0；只记录verified_by路径，报告本身未钉SHA。父任务逐项核现有报告：5个inputs正确，6个changed中test_content_version.py摘要已与工作树不同。不能把这些发现改写成原始数据损坏，也不能接受现有checker的零warning作为完整证明。
4. **W12-05/P2：历史会被覆写。** 临时树先把inventory改A形成unattributed历史，再改B并build(previous)：历史仍1条，旧时间/摘要被替换，previous本身也被修改。后续check仍无errors。需真正保留追加证据。

已过ZIP路径族、独立可信入口字节合同保持关闭；上述来源/格式/版本子项保持部分完成，不按自报整体关闭。独立审阅摘要在本轮`independent-review.md`，父任务已对主要反例做归档复现，本轮没有合并或修实现。

## 对照记录与图像的新纠正

旧战斗图的第五张100阳光卡是**卷心菜投手cabbagepult**，上轮审核将其误写冰莴苣，这是审核错误，本轮明确撤销。原生样板四卡尚缺该观察对应卡，不能据旧误识别新增冰莴苣。

新埃及地图与选卡画面证明相应页面存在，选卡豌豆显示75；旧“你的房子-第5天”战斗为100。没有同入口/档案/等级或覆盖链证据，不能将两者拼成同一关流程。recon的first_frame_6/14实际是模拟器游戏中心或其他游戏页面，不作PvZ首帧证明。5台割草机和截图时100阳光仍成立；初始阳光、真实跳过弹窗、精确加载doc2040仍未证。

差异记录的entry_identity写match，但B1说明仍identity unproven；JSON的9项实际是**4 match /3 mismatch /2 unverified**，旧计划4/2/3已过期。将身份按证据降级后应再重算，观察形状/卡价相同也不能授同关资格。记录里的metric.compared=true只算一次差异尝试，本轮不接受为原版签收。

原生帧仍是色块棋盘、无纹理卡片/割草机，尚缺原版墓碑/地形和声画。缺卡、卡库形态、表现等属于待归因/待实现，`conveyor_seed_bank`标签不能替代对原APK实际入口的证明。

## 当前进度与新计划

新二进制全量审计仍为parsed1809 / initializable1797 / mechanism0 / compared0；模块115中5 implemented、4 partial、1 data_only、105 unimplemented。已有1份差异尝试，**0份完整原版整关验收通过**。Boss2/罐子5/轨道5仍初始化阻塞。

下一批修Task3的wrapper、完整schema和版本报告/历史合同，同时纠正差异记录、绑定实际原版入口并连续取证。利用已有按ID通道补对应C++机制/卡组/资源/流程，完成首个P04/P05完整样板；不重新造启动通道或ZIP修复，不按误识别盲加卡，也不等全2070边/1743身份先完成。

随后按P06–P12覆盖全部机制/角色/场地/模式/Boss、长期档案、24流程和9服务，再做P13全量组合/性能/声画和P14真实Windows发行。已有工具无需重装；缺更新控制、实际入口/覆盖来源、同档连续声画/时序、服务账号/响应/资格、干净Win10/11环境与真实存档故障因果记录。81稳定工作包/80适用项、12类矩阵和完整范围保持。

新开发ZIP SHA256：`11f333fe52821a902fc5bc5d8d1659ae2e575116b80a942d5a49518fd4e8c185`；Setup SHA见机器记录。它们供本轮审阅，不能作为完整复刻发行。

最终一致性核对：139项主输入/51项采集指纹在审核中未漂移；81工作包、17覆盖层、8任务及12类矩阵一致，当前文档本地链接有效。全树git diff --check仅报既有CHANGELOG末尾空行，本轮tracked文档检查通过，未改CHANGELOG。
