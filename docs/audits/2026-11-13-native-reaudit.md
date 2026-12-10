# 2026-11-13 原生客户端再审核与独立验证

> **后续版本：** 已有进一步实现，最新[第二轮验证](2026-11-13-native-verification-2.md)关闭多个旧负例并列出剩余边界。本报告与JSON保留当时结果，不代表当前全部未修复。

本轮针对晚间审核后的实际工作树重新构建、对照数据并运行独立负例。**基础修复有进展，但上一批七项任务仍不能整体签收；完整复刻尚未完成。** 本轮没有修改产品源码，没有清理或还原 Android 档案。

- 审计 ID：`20261113T005938Z-reaudit`；开始于北京时间 2026-11-13 08:59。
- 分支 `feature/native-client`；HEAD `abcca37fde3fd06b01856779d43c65dc0885280c`。审核对象含未提交树，不能以远端 HEAD 代表当前实现。
- 开始时 20 项已跟踪修改、192 个未跟踪文件；文档后续新增另计。上次指纹集合中 12 个已知代码文件变化，另有新增测试。
- 完整机器证据：[本轮 JSON](2026-11-13-native-reaudit.json)。日志、私人导出和受控 probe 在忽略目录 `build/audit/20261113T005938Z-reaudit/`。
- 执行顺序：[新的剩余修复计划](../superpowers/plans/2026-11-13-validation-followup.md)。保留[上一批实施者记录](../handoff/records/2026-11-13-post-audit-batch1.md)，其“已完成”描述不取代本轮验收。

## 1. 新验证结果

| 核验 | 本轮结果及限制 |
| --- | --- |
| 独立原生构建与 CTest | 26/26，通过，89.85 秒；新构建目录，不复用旧对象文件 |
| 独立 SDL 桌面构建与 CTest | 33/33，通过，61.28 秒；帧与输入用例是内部回归，不是 APK 对照 |
| OBB / 字段工具 | 54/54、12/12；另 6 个 RTON 基础语义用例通过 |
| 独立解码 | Python 和 C++ 各对 2116 文档与 PyVZ2 比较，值及类型零差异；C++ 每次只接收一份对齐 slot，避免后续整个 corpus 放大预算 |
| 真实存档 | 3 份格式审计、独立值/类型比较通过，原件 SHA 不变；`migration_verified=false` |
| 原包/来源 | APK、OBB、blob 全量 SHA 与固定参考一致；1809 条 slot/payload/archive-file/目录与入口交叉核对零差异 |
| 成熟度 | parsed 1809 / initializable 1797 / mechanism 0 / compared 0 |
| 初始化阻塞 | Boss 2、罐子 5、轨道 5；与上轮相同，不是新增 3 关同版验收 |
| 入口/合同 | 1646 imported、163 synthetic；合同声明 5 implemented、4 partial、1 data_only、105 unimplemented，不是验收数 |
| 波次重新生成 | 与当前正式 JSON 完全相同，但相同生成结果不能证明算法正确，见 B04 |
| 设备与 CI | ADB 工具可用，`emulator-5554` 当前不存在；无新 Android 运行样本。最新 macOS 成功运行仍为旧 HEAD，不包含本地新增门槛 |

CLI 的 `capabilities.unimplemented=106` 仍把 data_only 并入；合同原表是 105+1。`levels_by_worst_module` 已分开为 data_only 11 / partial 2 / unimplemented 1792 / no_modules 4。不要把不同统计口径混用。

## 2. 上轮六项发现的逐项裁定

| 旧发现 | 已独立确认的修复 | 仍开放的门槛 |
| --- | --- | --- |
| A01 来源交叉绑定 | 关卡 package / release 矛盾被拒绝；重复入口、文档号及格式检查已补 | 合法 payload 摘要/长度、slot 长度、另一合法 archive path 仍接受；缺入口未阻止 mechanism，见 B02 |
| A02 波次解析 | 重复别名不再任选首项，40 条标 ambiguous；原始标量行类型保留 | 嵌套引用对遍历、共享 manager 动作 scope、完整原值和输入验证仍缺，见 B04 |
| A03 身后 Boss 命中 | 同一受控场景从 14 次损伤变为 0 次，HP 保持 100000 | 同帧更近普通僵尸被 Boss 分支越过，见 B06；原版碰撞形状未验收 |
| A04 非 Windows 测试 | `/U_WIN32` 单文件分支编译通过，便携分支创建自己检查的档案 | 实际 progress 调用点仍不能收拢已启动线程；Mac 新门槛未跑且漏目标，见 B01 |
| A05 RTON 放大 | 原 16665 B→2113536 B 构造已被 8×策略拒绝 | 没有计划要求的固定字符串/总节点/可注入预算，见 B05 |
| A06 辅助标签 | night 缺合同现在得到 unsupported，不再提高 mechanism | 任意伪 handler 的 implemented 声明仍可提高 mechanism，见 B03 |

这些结论既不回退已经有效的修复，也不把部分修复升级为整项完成。

## 3. 仍可复现的问题

### B01 / P2：真正调用点的线程创建失败未修复

`native/tests/progress_test.cpp:192` 附近仍顺序构造两个裸 `std::thread`，第二次创建抛错后，第一线程的可 join 析构触发 terminate；等待门的超时不会先于栈展开保护它。本轮只在审计副本把第二次构造替换为受控 `system_error`，并用退出码 86 的 terminate handler 捕获，实际退出 86。未改原测试，也未把这个受控 terminate 当作历史 `0xC0000409` 的已证实根因。

新增 `thread_start_test.cpp` 是另一份独立协议，注入第三次创建失败时前两线程已经可以互相开门；未测试计划要求的“仅第一线程启动”。其失败分支未持 `gate.guard` 写 `gate.open`，与等待线程有静态可见的数据竞争。需要共同的真实启动/取消路径，而不是测试中复制一份协议。

### B02 / P2：来源校验仍接受合法但矛盾的字段

`native/src/catalog.cpp:475` 的交叉比较未覆盖已读取的 payloadDigest / payloadLength / slotLength，需求也未保留 `source.file.path`。同一有效单关，分别更改 payload 摘要为 64 个零、payload_length 为 1、slot_length 加 4096、路径为另一 `.RTON`，均被真实 `loadCatalog` 接受。**真实 1809 条当前一致，这是负输入拒绝缺口，不是发现正式数据已经损坏。**

`inspectLevelSupport` 不检查 entries；把受控关卡需求缩为现有 implemented 的 seed_bank、声明数 1、无 unresolved，再清空 entries，得到 mechanism=true。现有缺表用例只对本来就不完整的关卡断言 false，无法证明这个门槛。重复 requirement ID 的 emplace 仍静默保留首项（静态核查）。

### B03 / P2：任意 handler 字符串仍被当作真实能力

`native/src/catalog.cpp:623`、`:743` 只要求 handler 非空、status 为 implemented。用真实合同加载器读入 night 的 `handler=NoSuchHandler`、fields 为空、activation=unknown，再对隔离的 night 需求调用检查，实际 mechanism=true、unsupported=[]。统一辅助标签检查已有效，但真实 C++ 注册、规范 tag 和源字段消费绑定仍未实现。

### B04 / P2：波次激活链及共享文档解析仍错误

1. `tools/obb/wave_layouts.py:117` 的 walk 先拆 list，漏掉解码器实际输出的 `[scope, alias]` 整体引用；Level.Modules→Link.Next→Manager 得到空 managers。仅在审计进程中改为先识别完整引用对后再递归，真实关卡中 **1708 个分类变化**，可达唯一 manager 变成 1709、未到达 100。这个诊断不是正式新基线，也没有提交修复；不能把当前 1712 个 planned_scanned 解释成原版本来未声明。
2. `:166` 用关卡 document 而非 manager.document 解析动作。双文档同名 Spawn 的内存例中，共享 manager 位于文档 1，却读取文档 0 的 Delay=999，预期文档 1 的 Delay=1。
3. `raw(dict/list)` 丢成 None；spawn 的 Weight=0、自定义字段等被删除。白名单摘要不能当无损源记录。
4. `main` 虽打印 blob/decoder 摘要，却未绑定 OBB 解压流、目录偏移及入口来源。当前实际输入本轮独立核对一致，但生成器对错配输入的拒绝仍无保证。

当前正式 sidecar 的动作计数为 resolved 29765 / ambiguous 40 / missing 12，未处理动作 8229；781 僵尸别名中旧表名字匹配 19。它仍是 **data_only，不驱动 C++ 模拟**。

### B05 / P2：8×字符串防护不是计划的全局解码预算

`native/src/rton.cpp:20` 使用传入 bytes.size()*8；`rton.hpp` 尚无 limits。相同 16665 B 文档追加 300000 B 合法 DONE 后填充后，仍展开 2113536 B 字符串并被接受。这只证实预算受尾部填充影响，**该小例本身没有超过计划的 64MiB**。不能把固定 8×当原版格式规则或完整资源边界。

总节点仍按单容器计数：两个各 600000 个布尔的子数组，输入 1200032 B，本轮成功解出至少 1200003 个值，超过计划的总节点 100 万。字符串构造先分配后 charge，缓存首建/RTID 派生串也未完整收费。所有 probe 使用受控小内存，没有做 OOM 实验。需恢复可注入、溢出安全、跨容器累加、分配前检查的工程限额。

### B06 / P2：Boss 优先分支越过更近的普通僵尸

`native/src/battle.cpp:1197` 在查普通僵尸前先损伤 Boss 并 continue。同 tick 线段同时交两者时，未选沿行进方向最先碰到的目标。控制状态夹具中 Boss 中心 4.5、普通僵尸中心 3.9、shot 从 3.9 前进一 tick：Boss HP 100000→99980，普通僵尸仍 100000；预期先命中普通僵尸。夹具从非 const Battle 的只读引用恢复可写状态安排几何，属于内部几何负例，不是 APK 运行样本。

## 4. 还缺的证据和环境条件

- Mac 新工作流只列了部分测试目标，遗漏 rton_test、rton_budget_test、android_save_fixture、requirement_trust_test、attack_lifecycle_test、entrypoint_trust_test、rail_layout_test 等；改为构建该无 SDL 测试配置的全部默认目标。**不运行 CTest、不启动 Mac 应用。** 新提交上的 AppleClang/Universal2 运行 ID、DMG 结构与依赖检查仍需取得。
- `gh api` 本轮只读重查：最近成功运行 [42929528070](https://github.com/MosesMuxiXie/pvz2-shuttle-pc/actions/runs/42929528070)，仍绑定旧 HEAD。未触发发布、推送或新构建。
- 本轮环境检查设备未找到；已有 ADB/Craft/Ghidra/ProcDump 不是缺失工具。恢复配置实例后先核对活动核心/OBB/画面，不清数据、不重新输入出生年月。
- 存档真实间歇失败仍缺首次实际占用者/堆栈/线程状态。新增 Restart Manager 是诊断增强，不能代替根因闭合。
- APK 真实首关身份、可重放输入、资源/PAM/音频和首个完整同版样板仍缺验收证据；联网九类服务仍按完整执行图逐项调查，当前未新增服务可用性结论。

## 5. 计划调整

先按新计划补线程调用点、完整来源、真实能力、波次链和固定预算，完成局部碰撞回归，再将同提交的全部测试目标送 Mac 编译。已通过的身后 Boss / package / release / 缺合同 / 便携分支修复保留，不重新实现。存档诊断继续单列开放，暂不能复现时不阻塞独立来源与样板取证工作。

81 个工作包 ID、全量范围和用户批准平台保持不变；首个样板仍只要求所选入口/角色/模块切片闭合。新增[本轮覆盖层](../handoff/scope-updates-2026-11-13.json)，叠加在旧覆盖层后；不重建或清零 3MB 基础快照。
