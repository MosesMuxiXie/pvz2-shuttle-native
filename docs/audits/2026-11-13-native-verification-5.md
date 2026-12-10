# 2026-11-13 第五轮审核与计划调整

> 当前结论见[第六轮验证](2026-11-13-native-verification-6.md)：旧schema失败已修、标准状态/冲突门槛已过；来源根与新混合链/矛盾状态仍开放。本文保留第五轮首次失败及时间边界。

本轮审核第四轮后的16个已知文件变动，无新增源文件。**线程、file身份/范围/scope、RTON语义/分配预算、完整Battle起点重叠的本地门槛已通过；阳光共享表及首落接线有效，但来源与状态门槛仍有可复现缺口，OBB工具有2项失败。完整复刻尚未完成。** 此次只改审核、计划和接手文档，没有改产品源码，也没有启动原版、模拟器或Mac程序。

- 审计：`20261113T085232Z-verification5`，北京时间2026-11-13 16:52开始。
- 分支`feature/native-client`；HEAD仍`abcca37fde3fd06b01856779d43c65dc0885280c`，当前改动属于未提交工作树。
- [机器记录](2026-11-13-native-verification-5.json)、[现行八项计划](../superpowers/plans/2026-11-13-validation-followup.md)、[81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)、[第五轮覆盖层](../handoff/scope-updates-2026-11-13-5.json)。首次日志、probe和私人导出位于`build/audit/20261113T085232Z-verification5/`；跨机clone不包含这些ignored证据。

## 1. 本轮验证

| 检查 | 实测结果 | 边界 |
| --- | --- | --- |
| 全新无SDL配置/构建/CTest | 26/26，64.03秒 | 仅复用固定依赖源码，未复用旧对象 |
| 全新SDL配置/构建/CTest | 33/33，40.28秒 | 不等于原版完整桌面验收 |
| OBB离线工具 | **58/60；2项失败** | 首次结果保留，未改断言或重跑掩盖 |
| dev字段工具/RTON基础 | 12/12、6/6 | 字段静态关联不等于业务迁移 |
| 独立RTON | Python与C++分别对2116文档：零差异 | C++逐aligned-slot导出，与独立PyVZ2严格比类型/值 |
| 3份历史Android档 | 格式/独立解码均通过，原SHA不变 | `migration_verified=false` |
| 1809入口来源 | slot/payload/archive-file与实际OBB目录零差异 | 旧460.1归档输入，不代表新设备组 |
| 阳光表再生成 | 与正式表相同；实际OBB路径标签比较1809行零差异 | 后者仍用同一resolver，不作独立算法/行为验收 |
| 全量关卡状态 | parsed1809 / initializable1797 / mechanism0 / compared0 | Boss2、vase5、rail5仍阻塞初始化 |
| 参考环境 | ready=false，`emulator-5554 not found` | 本轮没有启动程序，不能从旧在线记录推断当前状态 |
| Mac CI只读核对 | 最新成功仍run42929528070、旧HEAD | 尚无包含工作树修复的同提交CI，不启动Mac测试 |

两项OBB失败来自`tools/obb/test_sun_droppers.py:36,44`：第一项按schema1把dropper外层当五个标量；第二项仍要求frontyard_1有issue，而共享解析后已resolved。修复应验证schema2真实共享对象、原值/类型和负例，不能简单删除旧断言。

## 2. 已关闭的本地缺口

1. **Task2 / B02：** 错误`source.file.hash_scope`现为untrusted、mechanism=false，诊断`source-file:scope`；先前合法错误摘要、平移范围、缺/短file等仍有效。
2. **Task5 / B05：** `rton.cpp:214`在复制key前用引用取长度并计费。4096字节key、expandedBytes4097的probe仍按预算拒绝，拒绝前大分配从2次降为1次。UID二进制、容器深度及2116/3档独立正例通过。
3. **Task6 / B06：** 目标候选与排序共用segmentEntry，起点重叠取t=0。完整Battle的shot3.9、z3.9及4.1、Boss4.5，实测僵尸减20、Boss维持100000；身后Boss仍零伤害。内部半宽/形状未取得原版校准，不提升同版状态。
4. **Task3部分：** schema2改用PackageGraph共享解析，898 resolved/910 no_dropper_declared/1 ambiguous；真实frontyard_1引用document234/object132，五字段2/6/3/0.1/12。Catalog正式入口和native同ID夹具首落都tick120，金额50。旧270/120分裂关闭；这不代表完整GUI/回放或金额50已由原版证实。

Task1线程协议继续保留通过；本轮没有为上述已过子项安排重新实现。

## 3. 仍开放的实测问题

### V5-01 / P1：阳光sidecar没有绑定可信来源

`native/src/catalog.cpp:322–325`只检查blob摘要长度64，运行加载没有核对行package/document/slot及dropper的document/object/pointer。受控副本实测：非hex摘要、错误package、document、slot、object/pointer均被接受；进一步把错误来源记录的initial_delay改为0.25，首落由tick120变为15。

这说明“字段进入运行”已实现，但“来自指定原包”还没有门槛。应与波次共用真实OBB目录/解压流、blob、decoder及entry/对象定位校验；发行可用经离线验证并绑定构建的manifest，不要求玩家持有原APK。只重算sidecar自身摘要不能证明原始来源。

### V5-02 / P1：歧义与冲突未进入机制判定

真实总体mechanism仍0。为单独验证门槛，本轮用来源有效、只有sun_dropper需求的受控副本：status=ambiguous时没有天空事件，但`inspectLevelSupport`仍mechanism=true；lunarrainbowmarket_75原值base5/max3已被Catalog记为issue，Battle却用max(3,5)钳位，实测tick120/420/720，mechanism仍true。

支持度检查`catalog.cpp:892–948`没有把cadence缺失/ambiguous/issue与所需模块关联。先阻止未知配置作为已实现依据，再用对应原版核心调用链/隔离样本确定计时语义。原始base5/max3保留，不能把开发近似当原版通过。

### V5-03 / P2：查找失败可能被改写为无声明

`tools/obb/sun_droppers.py:126–131`仅按droppers数量决定状态。在内存构造的缺LevelModules namespace、同名别名歧义两种输入中，图边分别为unindexed_scope/ambiguous，最终却都变成no_dropper_declared。

当前正式表未找到太阳专属未解析边；910行不能因此全判错。364行有任意未解析边，其中包括演员/属性等非太阳边，也不能据此声称364行阳光错误。需要区分已证实无声明、解析不完整和歧义，保存必要激活链，避免前12条展示截断承担可信凭据职责。

### V5-04 / P1：离线测试合同与新schema不同步

首次完整工具运行60项中2项失败，原始日志保留。先补schema2正例和上述来源/解析负例，再做最小修复；后续只能按实际重新运行结果报告绿色，当前不得引用实施记录中的“全部通过”。

### V5-05 / P2：存档锁不证明历史故障根因

新`writeSave` publish锁包围staging/发布/清理，算防御性串行化。本轮回归通过；但旧recordBattleWin guard本就覆盖read-modify-write与唯一公开replace=true路径，import使用hard_link。源码注释声称两次并发rename造成delete-pending，尚无可达路径/实际失败堆栈支撑。没有确定性因果RED、实际句柄/权限及匹配PDB，历史AccessDenied/0xC0000409继续open。

Task4波次源未变，沿用前轮实际输入绑定、typed malformed原值及真实pointer缺口；此次不冒称重做了全部波次负例。Task7仍待同提交真实CI。

## 4. 参考与工具/信息缺口

- ADB、Craft、Ghidra、ProcDump/CDB、编译器等路径仍存在；不需要重新安装这些工具。本轮设备不在线，后续采样需要已隔离且更新受控的参考实例。
- 旧460.1原包/blob摘要重核一致；最后观察的460.9 OBB私有归档再次核得`93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be`、2096463872字节。它只是已保存的新组，不自动替换旧基线。
- 仍缺：天空生产者金额选择与base5/max3语义的匹配原版证据、所选首关完整独立回放/音频、真实存档故障因果证据、含当前修复的Mac CI。联网九类服务本轮无新增调查结果，仍全范围开放。
- 资源/PAM/音频工具与Windows安装编译器、签名/公证凭据在对应阶段核实；不要因当前PATH未发现就推断整机未安装。Mac启动测试依用户指令豁免，不能当作缺用户设备。

## 5. 计划调整与退出条件

保留[八项计划](../superpowers/plans/2026-11-13-validation-followup.md)和81稳定ID，第四轮计划另存快照。下一批：**修复schema2测试合同 → sun可信来源 → 图状态/issue与机制联动 → 共用波次来源核验与无损定位**。完成所选入口/演员/模块切片及P01隔离后推进P04/P05完整样板，再按原执行图覆盖全内容、界面、进度、联网和发行。

Task1/2/5/6本地关闭，保留回归；Task3只有共享解析/首落部分关闭；Task4/7/8与P01.1仍开放。没有新的原版compared通过项，不提高成熟度。全部审核事实及待办已同步接手入口和第五轮覆盖层；最终文档一致性/源摘要检查留在本轮`final-validation.json`。
