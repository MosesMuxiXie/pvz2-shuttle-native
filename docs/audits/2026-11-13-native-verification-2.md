# 2026-11-13 第二轮源码审核与验证

> **后续修订：** 最新[第三轮审核](2026-11-13-native-verification-3.md)关闭Task1及多个旧负例，发现RTON新增回归并撤回SunValue原字段假设；设备参考数据也已漂移。本文及JSON保留历史，不覆盖末次状态。

本轮针对上一份再审核之后的实际改动独立构建并复跑负例。**来源字段拒绝、波次声明链、固定总节点预算和线程创建失败清理已有有效修复；完整复刻仍未通过同版验收。** 本轮只修改审核/计划/接手文档，产品源码与真实档案未改。

- 审计 `20261113T020400Z-verification2`，北京时间 2026-11-13 10:04 开始；分支 `feature/native-client`，HEAD `abcca37fde3fd06b01856779d43c65dc0885280c`，对象包含未提交树。
- 与[上一份报告](2026-11-13-native-reaudit.md)指纹比较：17 个已知文件变化、4 个新源码文件（contact、module_contracts 两文件、共享线程辅助头）。
- [机器记录](2026-11-13-native-verification-2.json)保留来源摘要、实测负例与任务裁定；私有导出/受控夹具/日志在 `build/audit/20261113T020400Z-verification2/`。
- [现行八项计划](../superpowers/plans/2026-11-13-validation-followup.md)已按本轮结果增量修订，不另建一套任务编号；[81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)范围不变。

## 1. 本轮验证

| 核验 | 结果 |
| --- | --- |
| 独立原生配置/构建/CTest | 26/26，133.98 秒；全新构建目录 |
| 独立 SDL 桌面配置/构建/CTest | 33/33，60.81 秒；全新构建目录 |
| 离线工具 | OBB 56/56，字段工具 12/12，RTON 基础语义 6/6 |
| Python / C++ 独立解码 | 各自对2116文档与独立解码器比较，值/类型零差异；C++按单slot输入 |
| 真实 Android 档 | 3份格式/独立比较通过，原件SHA不变；`migration_verified=false` |
| 原包及关卡来源 | APK/OBB/blob全量SHA一致；1809条slot/payload/archive-file/目录/入口核对零差异 |
| 关卡成熟度 | parsed1809 / initializable1797 / mechanism0 / compared0；Boss2/罐子5/轨道5初始化阻塞 |
| 波次重生成 | 与正式JSON相同；planned1709 / planned_scanned4 / no_wave_manager96；resolved29765 / ambiguous40 / missing12 |
| 合同声明 | implemented5 / partial4 / data_only1 / unimplemented105；仅内部声明，不能代替字段消费及原版验收 |
| 环境 | ADB工具可用，emulator-5554未找到；无新增APK运行样本 |
| Mac | 配置已构建全部默认目标；最新成功Actions仍为旧HEAD的42929528070，不含工作树修复，未新运行或启动Mac程序 |

新测试全绿不覆盖下述额外负例。首次 `git diff --check` 发现 `CHANGELOG.md:9` 的既有空白行尾空格；本轮仅清理该处文档空白并保留首次失败日志，最终重查结果单独记录。

## 2. 已独立确认的进展

1. **来源四字段及重复需求：** 同一单关的合法payload摘要、payload_length=1、slot_length+4096、另一合法RTON路径现在均拒绝；重复requirement也拒绝。实施者记录仍称这五类未完成，已与源码/本轮实测冲突，应以本轮结果为准。
2. **线程第二次创建失败：** progress已使用同一runConcurrent；仅第一线程成功、第二factory抛错时能取消并join，正常返回`ok=false`诊断。上轮裸线程栈展开问题的这个路径已修复。
3. **波次引用对与共享scope：** 1708个受遍历遗漏影响的分类已更正，正式结果为1709个planned；共享manager在文档1时，CurrentLevel动作现在正确读文档1的Delay1，不再读本关Delay999。resolved action的raw_objdata保留复合Row和Weight0等原值。
4. **能力注册校验：** 未知tag、伪handler、非法activation及越级status会被加载器拒绝；data_only已在CLI单列。这个边界有实际改善，不能继续称“任意handler都接受”。
5. **固定RTON限制：** 已有可注入file/depth/container/valueNodes/expandedBytes；上轮两个60万布尔子数组现在以`budget exceeded: valueNodes`拒绝。padding不再扩大固定额度。旧2.1MB放大文档在默认64MiB内可正常解码，**这是策略正确改变，不是回归**。
6. **原近目标回归与Mac配置：** z.x=3.9的普通僵尸现能挡弹，Boss保持满血；Mac已改成构建测试配置全部默认目标并记录构建元数据。真正AppleClang/DMG验证仍需同提交运行证据。

## 3. 剩余可复现问题及任务裁定

### Task1 / B01：创建失败路径已过，worker异常路径仍失败

`native/tests/support/thread_group.hpp:41`的worker直接调用task，外部try只包线程创建；任务抛runtime_error不能正常返回诊断。本轮独立probe的进程退出码为3221226505（`0xC0000409`）；同一程序的第二创建失败case退出0、正确返回失败诊断。probe原本安装退出86的terminate handler，但这次实际观察是上述Windows异常码，不能把86写成实测结果。

这是测试辅助的受控异常，不证明历史存档failfast有同一根因。另task复制在try外，progress去掉同步gate后不保证两写同时开始；现有取消测试可等2秒超时后仍满足5秒上限（静态核查）。剩余合同是捕获worker/准备阶段异常、主动唤醒及真实并发起点，不重做已通过的第二创建失败路径。

### Task2 / B02：交叉字段已过，缺来源及file子块未闭合

`inspectLevelSupport`仍不检查entries：受控seed_bank单模块、声明数1、无unresolved，清entries后mechanism仍true。实际加载器还接受source.file.length=1、错误file.sha256、缺file子块；正式1809条本轮全部一致，**这些是拒绝边界，不是正式数据损坏**。可以保留旧格式的降级加载，但不应以不完整身份提高机制可信度。

### Task3 / B03：注册表仍未绑定具体源参数的消费

白名单能拒绝伪handler，却没有每关“原字段→归一化→运行读取”的凭据；仅sun_dropper需求的受控例仍可mechanism=true。注册表把SunValue列为implemented允许字段（`module_contracts.cpp:110`），而`battle.cpp:757`仍固定生成25阳光；没有发现该原字段的导入映射。seed_bank参数也仍有旧生成器公式重建。

这不是要求原字段直接塞到extra就必须被读取，而是要求证明转换路径与参数生效。当前全量mechanism仍0；未发现正式计数已被提高。剩余工作应补字段消费/参数变化证据，必要时下调声明，不再重写已有效的注册校验器。

### Task4 / B04：声明链已过，来源拒绝和异常值定位未过

`verify_sources`在optional env为空时只算摘要，入口摘要从不与可信来源比较；main丢弃OBB元数据且未绑定blob/目录/入口字段。即使明确固定正确blob/decoder摘要，伪造入口document999、OTHER.RTON、offset123仍被verify_sources接受。当前真实输入独立核对一致，但换输入不能保证拒绝。

同一波三条entry的pointer均为`/objects/1/objdata/Waves/0`，缺entry序号；malformed长对象仍截成80字符repr、丢失尾字段。已修的resolved raw_objdata不能代替malformed原值保留。波次仍data_only，未接入C++模拟。

### Task5 / B05：总预算有效，派生字符串/副本及测试正例仍缺

- 合法`{"x":RTID(0)}`，预算expandedBytes=2（仅够键）仍接受；0x84与0x83/0两条路径均漏派生串收费。named RTID预算6也生成更长结果。缓存首建的pool与JSON副本只计一次。
- `rawText`先构造再charge，array先reserve再核对总节点余量；需要分配前预算保证，而不是只在事后抛错（静态核查，未做OOM试验）。
- 新rton_budget_test的`!refuses(...,budget)`会把任何其他解析异常当成功。直接解码其two_arrays_positive与padding_positive夹具，本轮分别以`object key is not a string`退出1；因此默认/exact/padding“正例”不能证明解析成功。需要显式decode及值/类型断言，负例也必须匹配预期原因。

### Task6 / B06：旧近目标例已过，几何边界仍排序错误

候选普通僵尸按碰撞半径0.22筛选，却用中心z.x排序；Boss用左边缘排序（`battle.cpp:1205–1216`）。受控shot从3.9到4.0167、普通僵尸中心4.1、Boss中心4.5：起点已经接触普通僵尸区间[3.88,4.32]，仍先伤Boss20。普通僵尸HP保持100000、Boss降为99980，预期相反。

这是现有形状内的内部几何矛盾，不是原版形状验收；需要同一有向线段与两类区间的首次交点，保留已过的z=3.9与身后Boss回归。

### Task7 / Task8：外部证据仍开放

Mac配置与全部目标覆盖已成立；仅缺包含修复的真实提交、AppleClang/Universal2构建及DMG结构/依赖/摘要记录。用户豁免Mac启动测试继续有效。只读查询仍指向[旧运行42929528070](https://github.com/MosesMuxiXie/pvz2-shuttle-pc/actions/runs/42929528070)，本轮未推送/发布。

存档真实间歇失败未新复现，Restart Manager及受控sharing/readonly不能替代实际占用者与栈。其根因继续open；本轮worker异常码不可直接归因为旧存档问题。

## 4. 计划修订

保留八个Task和81个工作包稳定ID，仅执行上述剩余负例，不反复重新设计引擎或再生成全部计划。默认先做Task5真实预算正例及漏计费、Task1异常收拢，再补Task2来源门槛、Task3实际消费和Task4来源绑定、Task6区间碰撞；独立项可调序。Task7待可审阅同提交运行，Task8实际故障取证继续开放。

原始APK首个样板身份/输入、资源/PAM/音频、运行时波次和产品/联网验收仍沿完整执行图推进；只要求所选入口/演员/模块切片闭合，不等全部内容核完才取样。模拟器当前未连接，没有新增参考服务可用性结论。
