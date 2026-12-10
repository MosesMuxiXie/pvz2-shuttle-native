# 2026-11-13 第七轮审核与计划调整

> 当前见[2026-11-15第八轮Windows审核](2026-11-15-windows-verification-8.md)。用户暂缓其他平台；本文件旧平台/验证结论仅供追溯。

**本轮全新核心27/27、桌面34/34、OBB78/78通过。直接矛盾状态、同类太阳歧义和单独改字段的拒绝有效；新增两份清单仍未形成构建可信锚，入口四态/混合类型歧义及清单唯一覆盖仍开放。完整复刻未完成。** 本轮只审阅、验证及更新文档，没有修改产品逻辑。

审计`20261113T121845Z-verification7`，北京时间2026-11-13 20:18开始。相比第六轮5个已知文件变化、5个新文件；104项源码/输入摘要及变动文件副本留存。分支`feature/native-client`，HEAD仍`abcca37fde3fd06b01856779d43c65dc0885280c`，审核对象为未提交工作树。

[机器记录](2026-11-13-native-verification-7.json) · [现行八项计划](../superpowers/plans/2026-11-13-validation-followup.md) · [81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md) · [第七轮覆盖层](../handoff/scope-updates-2026-11-13-7.json)。日志、探针和完整私有副本均在`build/audit/20261113T121845Z-verification7/`，不随clone自动传递。

## 1. 验证结果

| 核验 | 本轮结果 | 证据边界 |
| --- | --- | --- |
| 全新无SDL构建/CTest | 27/27，81.33秒 | 新增artifacts一项，只复用固定依赖源码 |
| 全新SDL构建/CTest | 34/34，37.93秒 | 内部桌面测试，不是原版验收 |
| OBB工具 | 78/78 | 新增3项sun状态、5项inventory测试；旧首次失败保留 |
| dev/RTON基础 | 12/12、6/6 | 不构成业务存档迁移资格 |
| 文件inventory | 1831文件、23角色与当前树完全匹配；Python --check与C++逐行SHA通过 | 新增覆盖负例证明C++不保证路径唯一/完整，也未接运行时 |
| 原包来源 | APK/OBB/blob符合旧基线；真实PACKAGES流与blob一致；1809入口/slot/payload/archive-file零差异 | 仍是旧460.1归档，不接受设备新组 |
| 阳光字段 | 900份候选/22对象/4500字段独立PyVZ2核值/类型零差异 | 不是900个独立dropper |
| 新来源manifest | 899项/4495字段独立核值/类型零差异 | 当前值正确不等于多文件修改会被拒绝 |
| 再生成 | sun表、来源ledger、source_manifest均与正式文件相同 | 使用当前生成器，不作独立行为判据 |
| 关卡成熟度 | parsed1809 / initializable1797 / mechanism0 / compared0 | Boss2、vase5、rail5初始化阻塞仍在 |
| 参考设备/Mac | ready=false，emulator-5554 not found；Mac最新成功仍旧HEAD/run42929528070 | 未启动原版/模拟器/Mac；无当前修复同提交CI |

RTON、碰撞、存档和波次源码未变，本轮适用CTest通过。C++2116文档/3私档独立导出沿用第五轮，Python2116全文比较沿用第六轮；本轮未重复导出。3档`migration_verified=false`、存档真实根因open保留。第五轮58/60首次失败日志未覆盖。

## 2. 已验证的修复

- no_dropper_declared+非空候选、unresolved+非空候选先拒绝，V6-03的直接矛盾路径关闭。
- 已达一个Dropper并存同类太阳歧义目标、同alias未知scope，均为ambiguous；旧同类复现已关闭。
- 单独把sun.initial_delay改0.25现在因与source_manifest不同而拒绝；单独改entry document/slot/dropper pointer继续拒绝。非hex摘要也拒绝。正常首落仍120tick。
- 标准unresolved/ambiguous/冲突issue仍机制false，750tick无天空。base5/max3未被改写为已验收语义。
- inventory能发现单文件字节/大小漂移，当前1831行是真实完整树的正确正例。它是开发测试基础，尚非客户端来源可信根。

## 3. 仍开放的实测发现

### V7-01 / P1：旁置manifest与inventory可一起改，缺构建可信锚

`catalog.cpp:622–627`核旁置blob相等及decoder格式，701–738核两份值相等。`artifacts.json`只在测试读取；CMake仅注册测试，没有内置经审阅manifest摘要或运行时核验接线。生成器仍未验证实际OBB目录/预期decoder/完整源链。

在完整私有副本同时把sun与source_manifest的initial_delay改为0.25：旧inventory能发现漂移；重新用artifacts.build生成inventory后，**Python --check和C++artifacts均通过，客户端首落15tick、sun-only受控机制true**。协调entry/sun/manifest locator同样能15tick；合法但错误blob/decoder摘要、package/object矛盾也仍被加载接受。具体单文件拒绝应保留，来源大项不能关闭。

本轮原字段独立匹配证明当前正式值正确，不代表这些拒绝门槛已实现。下一步复用现有SHA基础，核原始输入并将经审阅canonical manifest摘要绑定构建，运行先验证内置锚；不能只增加第三份可互改文件。发行不依赖原APK/decoder脚本。

### V7-02 / P1：歧义只看首目标class，调换顺序改变结论

`sun_droppers.py:90–93`把targets压成首个objclass，130–140据此过滤。实测Modules引用Dropper与Other；对象依次为Level、SunDropper(Dropper)、LawnMower(Other)、SunDropper(Other)。已达1个太阳候选，Other明确有太阳替代，但首目标是Mower时输出resolved；只调换两个Other对象顺序就变ambiguous。

需保留并检查全部候选class/locator及源链，状态须对同一目标集合顺序不变。不同alias未知scope仍resolved，不能凭名字证明无太阳影响；同时也不能据此把881个带任意blocked边的正式resolved行全部判错。已过同类歧义回归保留。

### V7-03 / P1：入口未知态仍压成false，能被当作已证明无声明

`catalog.cpp:574–577`跳过非resolved声明，`catalog.hpp`仍只有declaresSunDropper布尔。在来源有效的受控frontyard_1副本中，entry阳光声明设unresolved或ambiguous并清targets，sun为no_dropper_declared且无候选，加载成功，无天空，**sun-only机制仍true**。

入口需保存absent/resolved/unresolved/ambiguous四态；没有sun tag或false不等于已证明absent。未知可以继续可加载并明确降级，不能用于完成机制签收。它与已关闭的“无声明但保留候选”是不同输入。

### V7-04 / P2：C++inventory计数可通过但实际漏覆盖

在完整副本中将一条level的完整row替换成另一条相同行，保持总1831行、levels1809和roles不变。C++artifacts exit0，却只有1808个唯一level路径；Python --check exit1。`artifact_test.cpp:136–174`未拒重复路径，计数不能证明全部关卡覆盖。

此项是新增核验工具缺口，不是声称真实正式清单已经缺行。正式1831行当前正确。应验证唯一路径、role对应及实际预期集合，再复用到构建/运行；不能把当前C++测试绿当完整来源签收。

## 4. 计划调整与前置

保留八项及81稳定ID，先补**入口四态 → 全部歧义候选/顺序不变性 → inventory唯一覆盖及可信构建锚/原始来源**，再与Task4共用波次验证。直接矛盾、同类歧义、单改字段、标准状态禁产等子项保留，不重复重写。

P01.1仍先做参考隔离/自动更新控制，再取天空金额、base5/max3原义、完整GUI/独立回放与音频。工具路径存在，不需重新安装ADB/Craft/Ghidra/ProcDump/CDB。缺的是上述原版证据、九类服务调查、实际存档故障因果证据、同提交Mac CI；Mac依用户约定只编译/结构/DMG，不启动应用或CTest。

P04资源、P05样板、P06–P13全部内容/界面/联网继续按执行图。P14同提交Windows安装/便携与Universal2 DMG及全范围签收后才能结束项目。本轮计划快照和接手文档已更新，最终一致性及104项源摘要检查记录在`final-validation.json`。
