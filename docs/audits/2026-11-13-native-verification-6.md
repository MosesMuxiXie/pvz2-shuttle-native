# 2026-11-13 第六轮审核与计划调整

> 最新见[第七轮审核](2026-11-13-native-verification-7.md)：直接矛盾/同类歧义/单改字段拒绝有效，入口四态、混合类别及可信锚/清单唯一覆盖仍开放。本文保留第六轮时间边界。

**本轮全新核心26/26、桌面33/33、OBB70/70通过；阳光旧测试、标准未解析/歧义/冲突门槛已修复。仍有三个已复现缺口：可信来源根、混合太阳引用解析、无声明与非空候选矛盾。完整复刻尚未完成。** 本次只审阅、验证和更新文档，没有修改产品逻辑。

审计`20261113T095833Z-verification6`，北京时间2026-11-13 17:58开始。相比第五轮9个文件变化，新来源台账`docs/evidence/sun-dropper-sources.json`；99项源码/输入摘要留存。HEAD仍`abcca37fde3fd06b01856779d43c65dc0885280c`、分支`feature/native-client`，有大量未提交实现，当前审核针对工作树。

[机器记录](2026-11-13-native-verification-6.json) · [现行八项计划](../superpowers/plans/2026-11-13-validation-followup.md) · [81包执行图](../superpowers/plans/2026-11-12-complete-replica-execution-map.md) · [第六轮覆盖层](../handoff/scope-updates-2026-11-13-6.json)。日志、探针和生成结果在`build/audit/20261113T095833Z-verification6/`，这些ignored证据不会随clone到另一台机器。

## 1. 验证结果

| 检查 | 本轮结果 | 限制 |
| --- | --- | --- |
| 全新无SDL构建/CTest | 26/26，73.16秒 | 只复用依赖源码，没有复用旧对象 |
| 全新SDL构建/CTest | 33/33，55.59秒 | 桌面内部回归，不是原版验收 |
| OBB工具 | 70/70，sun单套独立复审14/14 | 新增10项；第五轮58/60首次失败日志保留 |
| dev/RTON基础 | 12/12、6/6 | 不是存档语义迁移资格 |
| Python独立RTON | 2116文档，零差异 | 与独立PyVZ2严格比较类型/值 |
| 旧归档来源 | APK/OBB/blob SHA符合基线，实际PACKAGES解压流同blob；1809条来源零差异 | 只对旧460.1归档，不推断当前设备组 |
| 阳光表/来源台账 | 两份均与临时重新生成相同 | 当前正例一致性不代表错误输入会被拒绝 |
| 阳光原字段 | 900份候选记录、22个唯一对象、4500字段；独立PyVZ2核值/类型零差异 | 候选记录重复使用共享对象，不是900个独立dropper |
| 全量状态 | parsed1809 / initializable1797 / mechanism0 / compared0 | Boss2、rail5、vase5初始化阻塞不变 |
| 参考设备 | ready=false，emulator-5554 not found | 没有启动原版/模拟器，先P01.1隔离和自动更新控制 |
| Mac只读CI | 最新成功仍旧HEAD/run42929528070 | 不证明当前未提交修复；不启动Mac应用或CTest |

C++解码器、碰撞交点、存档与波次生成器源码摘要未变，保留第五轮对应独立证据，本轮适用CTest重新通过。没有重新导出C++2116语料或3份私人档，不能把旧导出写成本轮新取证。3档`migration_verified=false`和真实存档根因open继续保留。

## 2. 可以关闭的子项

- **V5-04：** 两项schema1旧断言已改为schema2真实原字段/共享定位验证；14项sun测试及70项OBB套件通过。
- **V5-02标准状态：** 受控来源有效、仅sun_dropper需求的联合探针中，ambiguous与unresolved均mechanism=false，750tick无天空；真实base5/max3保持原值、issue存在，现不再钳位，750tick无天空且mechanism=false。缺row也不升机制。
- **V5-03零候选部分：** 缺scope与同名歧义不再自动写成无声明，分别unresolved/ambiguous。
- **V5-01单项一致性部分：** 单改entry document、slot SHA或dropper document/pointer已拒绝。来源校验不能整项关闭，见V6-01。

新表为**898 resolved /764 unresolved /128 no_dropper_declared /19 ambiguous**。旧910“无声明”分类已调整；不能沿用旧分母解读。本轮正常首关Battle联合探针首落120tick通过，该结果不覆盖完整GUI或原版关卡对照。

## 3. 剩余发现

### V6-01 / P1：sidecar一致仍缺实际来源绑定

`native/src/catalog.cpp:600–603`只检查blob SHA长度64，609–652新增的是entry与sun元数据相等。package、object、decoder及五字段原值没有核对到可信原始输入/构建manifest。生成器`tools/obb/sun_droppers.py:147–165`也复制entry身份，未核实际OBB目录与blob/decoder预期来源。

父代理动态复现：64个非hex字符、错误package、仅错误object都接受；在正确locator上把initial_delay改为0.25，**首落15tick且mechanism=true**。同时修改entry declared_modules目标与sun目标到document999/object999/pointer999并改参数，仍首落15tick、mechanism=true。两个文件互相吻合不能证明它们对应原始归档。

本轮900候选/4500字段当前都与独立源一致，是正向数据证据；并没有关闭未来错生成、错来源或错字段的拒绝门槛。计划要求与波次共用实际输入验证，再绑定发行构建；运行时不要求玩家持有原APK。

### V6-02 / P1：已有一个候选会隐藏另一条太阳歧义

`tools/obb/sun_droppers.py:126–127`在有droppers时先返回resolved，随后才判断阻塞边。实际内存复现：Level.Modules声明Dropper与Other两个CurrentLevel引用；对象包含一个Dropper、两个同alias Other的SunDropperProperties。resolve只到达第一个，边为[resolved, ambiguous]，status_of却返回resolved、状态证据为空。已达一个+未知scope也错误resolved。

这不是要求把任意blocked边一律当太阳错误。正式台账有881个resolved行包含任意blocked边，其中大量是演员/属性引用，不能断言881行阳光错误。需对可能改变太阳选择的链先定状态，并为可排除的非太阳边保留依据。

### V6-03 / P1：无声明状态保留候选可绕过反向检查

只把frontyard_1行status设no_dropper_declared，保留正确单个droppers。`catalog.cpp:660–677`先走“非空候选中包含声明目标”分支，跳过无声明反向拒绝；加载成功。Battle不产天空，但受控sun-only支持度仍mechanism=true。现有测试只覆盖no_dropper_declared+空列表，没有覆盖此矛盾形状。

应先验证状态、候选数量与入口声明的矩阵，不让locator一致掩盖状态自相矛盾；正常resolved与未知状态处理各自保留回归。本轮只验证该缺口，没有修改产品实现。

## 4. 更新后的下一批

1. Task3先加矛盾状态矩阵负例并最小修复；它能独立审阅，不等待原版采样。
2. 修复已达候选与其他太阳歧义/未知链并存的状态优先级，重生成时逐项解释变化，不能为保数忽略证据。
3. 共用原始来源验证，补字段篡改/协调locator反例；随后Task4继续波次真实输入绑定、typed malformed值及可解引用pointer。
4. P01.1隔离参考并控制更新后取同版计时、天空金额及完整样板证据；P04资源/音频、P06–P13全量内容/产品/联网继续按81包推进。
5. Task7待含修复的真实提交与Actions Universal2/DMG证据；Task8保持真实失败句柄/栈及因果RED门槛。两者不能由本轮内部测试全绿关闭。

工具安装未发现新的必需缺项，ADB/Craft/Ghidra/ProcDump/CDB路径存在；当前缺的是已隔离可采样实例、具体原版计时/金额/音频证据、九类服务逐项调查、真实存档故障证据及同提交Mac CI。第五轮460.9私有OBB归档核验保留，本轮未启动/更新参考或重核该私有大包。

第五轮计划已原样保存，新计划、覆盖层与接手入口同步，Task1–8及81稳定ID保留。最终源摘要/链接/覆盖层一致性留在`final-validation.json`。
