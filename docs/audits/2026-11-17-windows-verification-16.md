# 2026-11-17 第十六轮Windows/data460.9验证

**本轮确认有工具、测试及取证进展，原生产品实现尚无新字节变化。** 对比第十五轮，10项既有输入改变，新增6项批次/归因材料；无新增产品源码文件。145项主输入、123项采集指纹，旧51项采集未被覆盖；HEAD仍abcca37。此次只核验和写交接文档，没有修产品代码。

[机器记录](2026-11-17-windows-verification-16.json) · [实施计划](../superpowers/plans/2026-11-17-windows-validation-followup-16.md) · [全部未完成项](../handoff/windows-remaining-2026-11-16.md) · [上一批自报](2026-11-17-windows-followup-15-batch-a.md)。自报“闭合”按本轮实际反例裁定；证据在`build/audit/20261117T114927Z-verification16-data4609-windows/`，私有原包和build材料不随clone自动传递。

| 检查 | 本轮实际执行 | 结论边界 |
| --- | --- | --- |
| OBB工具全套 | 158/158，147.509秒 | 无skip；剩余反例并未被当前测试覆盖 |
| 开发工具全套 | 49/49，18.841秒 | 无skip；builder源码未变 |
| 新启动负例测试编译+核心定向 | 8/8，33.64秒 | 仅重编译start_contract_test；复用第十五轮产品构建 |
| 桌面定向 | 3/3，1.71秒 | 默认内容、首战帧、launcher帧；不是新39项全套 |
| RTON/artifact | 6/6，1832文件匹配 | 全量C++30/39及独立2116解码保留原轮次 |
| 真实full来源 | 1809入口、900dropper complete=true | 缺pin/三文件协调交换仍拒绝，四态860/546/236/167 |
| 已有开发包 | 第十五轮ZIP/Setup/EXE SHA重核一致，无参dummy帧重新通过 | 本轮无新产品构建、打包或Setup执行，不授实际安装签收 |
| 本地原始归档 | OBB SHA93d92e78…完整匹配选择组 | 只证明本地归档，不证明当前设备APK/core |
| 参考设备 | **ready=false，emulator-5556 not found** | 没有启动/操作模拟器或改档，不能沿用旧ready=true；不是已证基线损坏 |

## 已修部分应保留，不重复实施

- 新start_contract_test已覆盖缺entry/requirement、trustedSource=false、包/slot错配，重编译执行通过；按ID启动/事实/smoke功能沿用，不再列为待开发。
- 单层同名wrapper反例现在ambiguous；生成/重建都使用graph，当前游戏派生表和编译锚未变。
- manifest.id=[]现在结构化拒绝；点名输入的错误SHA及关联报告字节变化能被拒绝。新f1c521…归因报告的5项inputs、6项changed及报告SHA本轮逐项正确，不继续将其称为过期。
- A→B普通历史追加且previous对象不变已修。
- 对照文档已将YourHouse5身份降级unverified、卷心菜卡名和场景分组更正；9项计数为3 match/3 mismatch/3 unverified，尝试1/通过0。该文档语义纠错项关闭，整关资格没有提升。

## 尚未关闭的来源合同

1. **W12-03：** 歧义Outer→歧义Inner→Hidden太阳的两层包装仍resolved；递归中途又回到直接类型排除。独立审阅另复现未知scope wrapper同类问题。不能用已修单层反例代表任意层。
2. **W12-04：** manifest.id=['level']仍TypeError，manifest.candidates=[null]仍AttributeError；CLI实测exit1、stdout空和traceback。新增候选测试验证的是ledger额外candidates字段，不是生产manifest的候选对象。需要按实际schema修。
3. **W12-05/报告：** 正确签名报告只留entrypoints一项inputs仍errors0/warnings0，缺另四项未拒绝。合法更新source_manifest并签reportB后，保留原字节的reportA会拿今天的输入去核而错误失败；历史报告尚无冻结材料绑定。
4. **W12-05/历史：** A→B→A的长度为1/2/2，第三次回滚缺历史，check报告latest不匹配；history中的null仍会被过滤删除。deepcopy修复不等于完整追加合同已过。

这些是独立审阅及父任务实测的既有合同问题，不是新设平台/架构要求。原始full正例仍过，不据此称全部数据不可信；所选模块签收需闭合其实际依赖，P01/P04取证与资源可独立推进。证据为本轮source-probes、semantics、content-version-probes、history-probes、review-supplement；审阅摘要见independent-review.md。

## 新参考进展与开战条件

`logcat_flow15.txt:7936`明确记录18:18:05加载egypt5.rton；入口表basename唯一为egypt_6/doc617/EGYPT5.RTON，payload候选1aeb8193…。这是新的**加载表名与归档入口归属**证据，不再只有显示标题。CDN路径探测FileNotFound不是下载成功；实际消费payload字节和core/脚本覆盖仍未证，旧YourHouse5也没有因此获得身份。

原生egypt_6 facts本轮实跑：初始350、6卡槽、4张预设卡、5行/5割草机、8波/1矿车，approximations含railcart/requirements:unresolved/wave_manager。原版选卡列表与预设deck不同，不能仅凭豌豆75对100判全局经济错。

pick_4cards/pick_start2实际显示5张已选且仍有空卡槽；20帧开始采样末帧仍是选卡画面。先测试是否未满足所需卡数/按钮enabled条件，再查输入命中和handler。该原因**尚未证实**，不能直接说没有开始控件、按钮坏了或已经进入战斗。新计划要求恢复克隆、备份测试档、一次受控验证，不购买付费卡、不清原玩家档。

## 实际进度与实施次序

新执行的全关审计仍parsed1809 / initializable1797 / mechanism0 / compared0；115模块仍5 implemented/4 partial/1 data_only/105 unimplemented。Boss2/罐子5/轨道5初始化阻塞保持。一次差异尝试不是原版通过，当前仍没有完整原版样板。

下一批：限定修Task3剩余递归/schema/报告快照/历史回滚；同时恢复5556，优先验证egypt_6选卡开战条件与实际加载覆盖链，取得连续首帧至结算/保存重启样本。利用现有按ID通道补样板机制/声画/流程；若轨道切片不适合首样板，选择另一可命名加载且可闭合的入口，不退回标题猜测。

之后按P06–P12完整机制/角色/场地/模式/Boss、长期档案、24流程、9服务推进，P13全量组合/性能/声画，P14干净Win10/11真实安装/互动/升级卸载及portable迁移。81稳定工作包/80适用、12类矩阵不缩减。缺的是参考在线、更新控制、实际字节/覆盖链、连续声画/时序、服务资格、干净Windows及真实存档故障因果材料；已有工具不用重装。

最终一致性核对：145主输入和123采集指纹未漂移，81工作包/18覆盖层/8任务/12类矩阵一致，当前文档链接有效。全树git diff --check仍仅报既有CHANGELOG末尾空行，本轮tracked文档检查通过，未改CHANGELOG。
