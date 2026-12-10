# 2026-11-13 第四轮审核与计划调整

> 已由[第五轮验证](2026-11-13-native-verification-5.md)更新：file scope/键预算/完整Battle重叠已过，阳光共享表和首落接线有效；新来源/状态缺口与2项工具失败见新报告。本文件保留历史时间边界。

本轮核对第三轮之后的10个已知文件改动和3个新增文件（阳光候选提取器、测试、sidecar）。**RTON两个语义回归和file摘要/范围错配已修复；碰撞起点重叠仍失败，阳光候选尚未进入正式路径。完整复刻未完成。** 本轮只改审核/计划/接手文档，没有修改产品源码，没有启动原版启动器。

- 审计：`20261113T053228Z-verification4`，北京时间2026-11-13 13:32开始。
- 工作树：`feature/native-client`，HEAD `abcca37fde3fd06b01856779d43c65dc0885280c`，仍有大量未提交实现。
- [机器记录](2026-11-13-native-verification-4.json)、[现行八项计划](../superpowers/plans/2026-11-13-validation-followup.md)、[81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)。私有导出和probe在`build/audit/20261113T053228Z-verification4/`。

## 1. 独立验证

| 核验 | 本轮结果 |
| --- | --- |
| 新原生配置/构建/CTest | 26/26，145.89秒 |
| 新桌面配置/构建/CTest | 33/33，77.99秒 |
| 离线工具 | OBB60/60、字段12/12、RTON基础6/6 |
| 独立解码 | C++、Python分别对2116归档文档零值/类型差异；C++无解码错误 |
| 真实历史档 | 3份格式/独立比较通过，归档SHA未变；migration_verified=false |
| 来源核对 | 固定APK/OBB/blob摘要一致；1809条slot/payload/archive-file/目录/入口零差异 |
| 阳光新表 | 1809行来源document/slot摘要一致，独立重生成完全相同；不表示实际激活链已绑定 |
| 关卡成熟度 | parsed1809 / initializable1797 / mechanism0 / compared0；Boss2/罐子5/轨道5阻塞 |
| Android | 只读检查；设备仍为数据460.9/新OBB组，与配置的旧460.1基线不匹配，ready=false；本轮未启动、未写设备 |
| Mac | 最近成功运行仍旧HEAD的42929528070；无新同提交运行，不启动Mac应用/CTest |

所有离线原包比较仍针对旧460.1归档，不是设备新460.9内容的验收。

## 2. 已核实有效的修复

- **B05 UID/深度回归关闭：** `ff000000` numeric UID现在正确解为`RTID(1.2.000000ff@S)`；4层数组在depth=1下明确拒绝。旧RTID/缓存预算负例和真实corpus继续通过。
- **B02摘要/范围绑定有效：** 另一合法file SHA、覆盖但偏移的file范围现在untrusted且mechanism=false；缺entry/file、短file和旧来源负例继续有效。
- **B01本地门槛继续通过：** 共享runner/异常收拢/共同起点未变，适用回归再次通过，不重新实施。
- **B03增加了可追溯候选表：** 实际五字段已列出，未再把SunValue塞进SunDropper对象。但新表没有接入运行时，也没有解决共享模块解析，不能称原字段消费完成。

## 3. 本轮仍开放的实际路径

### B06 / P2：只测近边缘会漏掉起点已重叠的实体

`contact.hpp::reaches`及`battle.cpp:1213`仅接受近边缘在线段内，没有做线段与完整区间求交。半宽0.5的模型下，shot起点3.9已在中心3.9或4.1的僵尸体内，近边缘在起点身后不等于没有接触；接触参数应为0。

本轮复跑完整Battle，一tick后两种旧夹具均是普通僵尸HP仍100000、Boss由100000降为99980，预期相反。第三轮一度通过的起点重叠路径已回退。`runContactWindow`仅测辅助函数并将重叠排除写成正确结果，不能证明Battle行为。

修复应统一使用形状区间的进入/退出参数，覆盖起点在内、穿过区间、完全在后和等距；不能继续用不同边缘常数追逐特定例子。内部半宽仍不是原版尺寸证据。

### B03 / P2：新表未绑定共享模块，正式入口与测试夹具不同

新表1809行实际是1793个`missing`、16个本地候选，全部`sun_values`为空。`missing`仅表示扫描本关文档未找到，不能解释为原版无模块；生成器的ambiguous计数还包含missing，不能把两个数相加。当前C++未读取`sun_droppers.json`。

首关需求已明确连接到document234/object132的DefaultSunDropper；其2/6/3/0.1/12确与`content/native/frontyard_1.json`五个extra值相同，**该静态样板比对通过**。但正式`runFirstBattle`读取`catalog.levels`中的`content/levels/frontyard_1.json`，回放/first_battle测试读取另一个native夹具。本轮同一C++模拟实测：正式catalog首落tick270，native测试夹具tick120。这是实际入口/测试分叉，不能用夹具绿替代正式路径。

另有已声明的真实边界：`lunarrainbowmarket_75`通过本关SunDropper绑定到base5/max3；直接映射到当前构造器会触发cap<base校验。当前未接线，不能称现有运行回归；后续先核原语义，再决定转换/验证，不把合法源候选悄悄丢弃。

### B03：50阳光是候选，不是已证实全局原版规则

当前代码把天空阳光从25改为固定50。原包document2077的`PowerPropsSunProducer`确有TypeName=SunProducer50/Amount50，但同时存在0、5、10、25、60、75等多种生产者。存在一个Amount50对象，不证明天空必选它；仍需原代码调用路径或隔离同版样本证明。

独立审核指出移除`sky_sun_value=75`违反上一版计划的保留条款。**本轮裁定：** 75可选参数是早先错误SunValue假设引出的额外能力，不是用户完整复刻的明确要求；不把恢复它列成发布必做。撤销那条额外保留约束，但固定50仍只可作为待核的开发假设，不能升级原版验收。这项裁定不等于认定50错误。

### B02 / P2：source.file.hash_scope未验证

把`source.file.hash_scope`从archive-file改成aligned-slot，实际加载后仍trusted且受控seed_bank需求仍mechanism=true。新摘要/精确范围绑定没有覆盖这个既有合同字段；外层source.hash_scope校验不替代file子块scope。真实1809条本轮均一致，此问题是错误输入拒绝，不是正式数据损坏。

### B05 / P3：key副本仍先分配后计费

语义回归已修，但`rton.cpp:212`先`key.get<std::string>()`，下一行才收费。4096字节键、expandedBytes=4097的小型分配观测得到预算拒绝前两次≥4096字节分配，表明保留键副本在余量检查前已复制。需要将检查提前；不重新设计已通过的解析器，也没有进行OOM试验。

### B04及外部证据

wave_layouts源码与第三轮SHA相同，正确pins仍不绑定实际OBB/entry身份、源pointer/typed原值合同尚未闭合；本轮未把同一缺口伪称新增发现。Task7同提交Mac运行、Task8实际存档失败证据、P01.1参考隔离继续开放。原版资源、玩法、产品与联网的全量验收条件不变。

## 4. 更新后的执行顺序

保留八个Task及81工作包ID：**Task6完整区间碰撞与原回归 → Task3统一正式入口/共享模块消费 → Task4复用严格输入绑定 → Task2补scope与Task5提前计费小修 → Task7/8证据门槛**，独立项可调序。Task1、UID/array深度及摘要/范围修复只保留回归，不重做。P01.1在进一步APK玩法采样前完成，独立C++工作不等待参考隔离。
