# 2026-11-17 第十四轮Windows/data460.9验证

**本次确有新实现，但尚未完成高精度复刻。** 对比第十三轮：6个既有文件改变，新增2个工具源码/测试文件和2项版本/自报材料，共134项输入指纹，另固定6项采集manifest/截图指纹；HEAD仍abcca37，原生源码、编译锚、派生游戏数据与原始460.9组未变。此次审核只写证据和交接文档，没有修改产品实现。

[机器记录](2026-11-17-windows-verification-14.json) · [新实施计划](../superpowers/plans/2026-11-17-windows-validation-followup-14.md) · [完整未完矩阵](../handoff/windows-remaining-2026-11-16.md) · [上一批自报](2026-11-17-windows-followup-13-batch-a.md)。自报里的“全部关闭”和部分场景说明以本轮实测纠正为准，原文件保留历史。证据目录`build/audit/20261117T032858Z-verification14-data4609-windows/`和`build/reference/`为本机材料，不随Git clone自动传递。

| 检查 | 本轮新执行 | 结论与边界 |
| --- | --- | --- |
| OBB工具全套 | 133/133，169.061秒 | 无skip；测试通过不代表剩余来源反例已覆盖 |
| 开发工具全套 | 49/49，27.769秒 | 默认编码；包含ZIP修复回归 |
| 核心定向 | 7/7，46.4秒 | 复用第十二轮构建，不是新全套29项 |
| 桌面定向 | 4/4，11.1秒 | 复用旧构建，不是新全套38项 |
| RTON / artifact | 6/6；1832文件/24role检查通过 | 2116文档的第二解码器核对仍保留基线日期 |
| ZIP边界 | PowerShell7.6.9与5.1均拒绝3类旧反例，安全新parent通过 | 危险路径只跑纯函数，无删除或压缩副作用 |
| 实际开发包 | 更新脚本生成安全新ZIP，2662项、7580608 bytes；EXE与旧构建一致 | 复用旧CMake树执行build/install，无新原生编译；异cwd无覆盖参数dummy一帧通过 |
| 参考克隆 | instance1/emulator-5556完整OBB SHA/data460.9/core460.10匹配，ready=true | 默认原实例5554已停，默认check退出1不是基线损坏；本轮未操作UI/启动或改档 |
| 原版采集 | 三份manifest列出文件摘要均匹配，另固定6个manifest/PNG摘要 | complete只说明采集完成；不授流程或关卡对照签收 |

新ZIP SHA256：`a28df6ce0559d5f863892d49219c782e9062916e7447efdff774edc1caad5f91`。Setup沿用第十二轮并重核摘要一致，本轮未重编译或执行安装程序；没有干净Win10/11或真实互动验收。新ZIP不是正式发行。

## 已通过的修复

1. **W12-01已测路径族关闭。** 缺失直接parent但更上层为junction的ZIP路径、Zip为stage/build祖先均被拒绝；原源码目标及既有链接parent继续拒绝。两shell安全新parent接受，实际安全ZIP也通过。不扩展成对所有文件系统竞态的保证。
2. **W12-02可信入口合同关闭。** full使用独立批准记录中的入口SHA；1809入口、2116目录/文档、900个dropper正例complete=true。无可信pin和真实beach_1/beach_10三文件协调交换均complete=false。调用者从被测表自算期望值不满足合同，不能据此指责已实施的可信pin失效。
3. 缺失OBB返回结构化错误，不再抛FileNotFoundError；已知太阳别名的未知作用域会产生歧义；新增`content-current.json`准确记录选择时与当前摘要。这些是部分进展，并不关闭下面剩余项。

## 独立审阅及实际反例

- **W12-03：** 同样documents/paths，生成器ambiguous而`source_validation.rebuild`为resolved，原因是重建漏传太阳别名词表。已知Dropper加`Other@NoSuchNamespace`仍resolved，没有证明未知目标类型无关。不能把只增加已知别名词表等同解决任意未知声明。
- **W12-04：** 合法JSON的manifest根为数组仍抛AttributeError；本轮坏RTON缺DONE仍抛RtonError。独立审阅另见行null/错误slot_length、截断pgsr与坏压缩输入的AttributeError/TypeError/struct.error/zlib.error，CLI可能没有JSON输出。需要显式schema及格式边界转换，不全吞编程异常。
- **W12-05：** 现有记录errors=0/warnings=2且状态unattributed，属诚实记录；但只改历史status为verified且verified_by=null就变成零warning。错误recorded_for和伪历史摘要也不报错，证据校验仍缺。
- 本轮比对冻结选择快照：1809行中1263行只变activation_sha256，其余行字段和根字段相同；inventory只改变source_manifest一项。原始数据组未变。这提供派生变化定位，尚未自动把历史重签为verified。

本轮通过代码审阅技能取得独立只读反馈，父任务重现实质反例；未合并或改产品。审阅摘要在证据目录`independent-review.md`。已有通过项只留回归，不再列成下一批重做目标。

## 原版画面纠正与入口未知

- 战斗标题为“你的房子 - 第5天”，画面阳光100、5张卡：豌豆100/向日葵50/坚果50/土豆雷25/冰莴苣100；可见**5台割草机**。已在战斗中的截图不能证明初始阳光。
- 名称含skip-dialog的截图实际仍是普通战斗，阳光50，无弹窗、无30钻石文字；不能由此确认投降/付费跳过效果。没有连续导航证据，不能确认无地图或选卡流程。
- `frontyard_5`静态候选为doc2040、YOURHOUSE5、310阳光/4卡/12波且含BowlingBulbMinigame；显示标题不能证明原版此时消费该文件。应查真实加载入口/脚本或core覆盖/档案阶段，再解释差异。
- 每份采集都没有当场重算OBB SHA；另外的完整克隆身份检查匹配。两类证据可共同引用，不能篡称每帧都做过完整身份检查。
- 克隆与独立私有配置已存在，原实例保留。更新冻结、统一输入/时钟/随机/音频测量尚未证明；P01整体只算部分完成。本轮未清数据、改配置或操作模拟器UI。

## 实际进度和新顺序

仍为parsed1809 / initializable1797 / mechanism0 / compared0；115模块为5 implemented /4 partial /1 data_only /105 unimplemented。Boss2、罐子5、轨道布局5仍初始化阻塞。初始化数和内部测试不能变成完整复刻比例。

下一批关闭Task3剩余语义/格式/版本证明合同，同时推进P01/P03运行时入口绑定和连续样本；随后实现最小原生指定关卡路由及对应声画/暂停/结算/保存流程，产出第一份真正完整的P05对照。不要从错误“6割草机/已证30钻石”开始开发，也不要等全2070边/1743身份才开始样板。

之后按P06–P12全部机制、角色、模式/Boss、长期档案、24流程、9服务滚动推广；P13全量组合/性能签收，P14真实Win10/11安装、互动、升级卸载与portable迁移。仍保留81稳定ID、80当前Windows适用项和12类剩余矩阵；范围没有缩减。

已有工具无需重装。缺的是更新控制、实际入口与覆盖来源、连续且含音频/时序的原版样本、服务账号/响应/资格和干净Windows验收环境；真实存档故障因果证据也仍待取得。详见新计划的逐项输入、代码位置和退出条件。

最终核对：134项主输入及6项采集指纹在审核期间未漂移；81工作包、16覆盖层、8任务和12类矩阵一致，本轮文档本地链接均有效。全树`git diff --check`仍仅报既有CHANGELOG末尾空行；本轮修改的tracked文档检查通过，未修改CHANGELOG。
