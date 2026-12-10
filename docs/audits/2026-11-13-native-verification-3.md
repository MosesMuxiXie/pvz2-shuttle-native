# 2026-11-13 第三轮审核：关闭有效修复，校正原始字段依据

> **后续版本：** [第四轮审核](2026-11-13-native-verification-4.md)已验证UID/array及file身份修复，发现完整Battle起点重叠回退与正式入口/夹具分叉。本文和JSON保留历史；参考漂移门槛仍有效。

本轮对象为上一份验证后的未提交树：16个已知源码/数据文件变化，没有新增源码文件。**线程异常收拢及多项旧负例已通过；RTON出现两个额外回归，来源/波次输入/原字段消费与几何仍需补齐。完整复刻未完成。** 本轮未改产品源码或手动写入/清理档案；三份归档存档SHA不变。设备参考数据在启动器运行期间发生漂移，见第5节。

- 审计ID：`20261113T031213Z-verification3`，北京时间2026-11-13 11:12开始。
- 分支 `feature/native-client`，HEAD `abcca37fde3fd06b01856779d43c65dc0885280c`；远端提交不包含这些工作树修改。
- [机器记录](2026-11-13-native-verification-3.json)、[现行八项计划](../superpowers/plans/2026-11-13-validation-followup.md)、[稳定81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)。原始日志和私人导出在 `build/audit/20261113T031213Z-verification3/`。

## 1. 新验证结果

| 项目 | 结果/边界 |
| --- | --- |
| 原生独立构建/CTest | 26/26，50.61秒 |
| 桌面独立构建/CTest | 33/33，41.07秒 |
| 工具 | OBB56/56、字段12/12、RTON基础6/6 |
| 独立解码 | Python、C++各对2116真实文档零值/类型差异；C++逐slot解码、所有文档均检查，无解码错误 |
| 私人档案 | 3份格式/独立解码比较通过，原件SHA不变；migration_verified=false |
| 原包/真实来源 | APK/OBB/blob摘要仍匹配；1809条slot/payload/archive-file/目录/入口核对零差异 |
| 成熟度 | parsed1809 / initializable1797 / mechanism0 / compared0；Boss2/罐子5/轨道5阻塞不变 |
| 合同与波次 | 115类合同仍5/4/1/105内部声明；1709声明可达、4扫描候选、96无manager；仍data_only |
| Android | 首次45秒等待超时，随后上线并短暂ready=true；启动器运行期间数据变为460.9、OBB改变，末次ready=false。没有进入玩法对照 |
| Mac | 全默认目标配置保留；最新成功Actions仍旧HEAD运行42929528070，未实跑工作树新改动，不运行Mac应用/CTest |

首次两套后台构建未获得完整退出结果，原日志保留；在同一独立目录、未变源码上恢复完整构建后运行上述全套。依赖探针曾先于native库产出而链接失败，后在库完成后重建通过；这是审计执行顺序问题，不是产品缺陷。独立比较不以中断尝试或旧构件代替。

## 2. 本轮可以签收的局部修复

- **Task1本地门槛通过：** worker异常现在正常返回`ok=false`及原诊断；独立probe退出1是自身为“报告失败”设计的退出码，不再是进程异常退出。第二创建失败退出0并取消/join。任务复制在try内，progress使用共同StartGate，新增故障用例及全套均通过。关闭该Windows本地子任务，不推导历史存档failfast根因已明。
- **Task2缺来源降级有效：** 缺entry、缺file子块、file过短现在阻止受控implemented-only关卡的mechanism；旧合法payload/slot/path矛盾仍拒绝。继续保留这些回归。
- **Task5旧负例通过：** 空RTID、named RTID、缓存初建副本的小预算例现在明确拒绝；正例改为真实decode和值/类型断言。总节点、输入、对象深度和已计费字符串仍有防护，不再沿用旧“假阳性”结论。
- **Task4/6有改善：** 同波entry已有唯一序号，malformed repr不再截断；z=4.1原挡弹例现通过。下面只列剩余边界，不重做这些改动。

## 3. 必须校正的计划依据：SunValue不是本包的SunDropper字段

直接扫描固定blob的2116文档，共找到**23份SunDropperProperties，0份含SunValue**。实际字段为：

`InitialSunDropDelay`、`SunCountdownBase`、`SunCountdownRange`、`SunCountdownIncreasePerSun`、`SunCountdownMax`。

此前计划要求“从原SunValue字段导入”缺少依据，本轮撤回。新增`sky_sun_value=75`可配置行为已经生效，但`behavior_test::runSkyValue`是直接设置桌面extra的合成用例；不能据此称原字段已消费，也不应删掉这个可用参数或继续强迫导入不存在的字段。

Task3转为核对上述真实五字段的source pointer→转换→桌面extra→实际时间事件；同时检查seed_bank等真实字段。当前C++/Python合同仍声明另一组SunInterval/SunValue等名称，尚无来源映射凭据。后续应修合同依据、必要时下调实现声明，而不是围绕错误字段继续加测试。证据见本轮 `actual-module-fields.json`（只保存字段名、数量与对象位置，不发布完整原数据）。

## 4. 剩余问题

### B05 / P2：RTON二进制UID被错误校验为UTF-8

`native/src/rton.cpp:166`把numeric RTID的4字节UID交给`chargedText(4)`，该函数验证UTF-8；UID本来是二进制数。合法小样本UID为`ff 00 00 00`，独立解码器得到`RTID(1.2.000000ff@S)`，当前C++拒绝为`invalid UTF-8 lead byte`。

**这是受支持输入分支的回归。** 本轮2116个真实文档与3个私人样本仍全部通过，不能把小样本回归夸大为本包全量失败。应分开“有预算的原始字节读取”和“带UTF-8校验的文本”，保留计费但不把任意二进制数当文字。

### B05 / P2：嵌套数组绕过depth限额

array分支对子元素调用`value(depth)`而未递增容器层级。合法4层嵌套数组、`limits.depth=1`本轮被接受。只验证256/257层对象不能覆盖此路径。应为object、array及混合容器统一深度口径，用2–4层小额度负例验证，不做栈溢出/OOM实验。

### B02 / P2：合法file摘要仍未交叉绑定

`fileDigest`目前只检查64位十六进制格式；改成64个a仍`trustedSource=true`，隔离seed_bank需求仍mechanism=true。把file范围起点减1、长度加1，只要覆盖payload也仍可信。正式1809条数据本轮均一致，未发现实际表损坏。

剩余是**身份一致性**而非“缺来源”检查：在同一archive-file范围内应核对file摘要/精确范围与payload及原目录合同；若允许archive-file与payload不同，要记录明确关系和各自实际哈希依据，不能只测坏格式或包含关系。

### B04 / P2：强制两个摘要仍不验证入口与OBB

blob/decoder pins改为必填，缺pin拒绝已有效；但有正确pins时伪entry的document999、OTHER.RTON、offset123仍被`verify_sources`接受。入口SHA只计算不对照，main仍丢弃`read_packages`的来源元数据。需要实际OBB解压流/目录与blob及entry逐字段绑定。

malformed完整repr比截断改善，但仍是Python字符串而非可直接消费的JSON原值；pointer中的`/Entries/`也是输出自造段，并非源Waves嵌套数组真实JSONPointer。这两项按原无损/源定位接口补齐，不把它们等同于已发生玩法损坏。

### B06 / P2：筛选用0.22，排序却用0.5

普通僵尸候选以中心±0.22筛选，却按中心−0.5排序；Boss以半宽0.5筛选/排序。反序夹具：shot3.9→4.0167、Boss中心4.45、普通僵尸中心4.2，按现有候选区间应先接触Boss边缘3.95，再接触僵尸边缘3.98；实际先伤僵尸20、Boss不变。

不能以另换一个排序常数来修；需要候选筛选与排序共同使用同一个有向线段/形状交点，起点重叠的接触参数为0。0.22和0.5均是当前内部模型数值，不是已测原版尺寸。

## 5. 参考环境、联网及未完成范围

ADB现在线；首次上线检查时APK26.10.1/versionCode460、OBB、外置核心Build460.10、数据460.1匹配。但打开启动器后复核发现数据记录变成**460.9**、设备OBB变成2096463872字节，SHA`93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be`。APK与核心SHA未变，末次baseline_mismatches包含OBB大小及摘要，**ready=false**。不能用此前短暂ready=true覆盖末次失败。

本轮没有点击更新，但变化发生于启动器前台“检测更新”期间，与启动器后台增量更新一致；没有逐请求/写文件跟踪，具体触发链尚未证实。此前“启动不改变固定组合”的预期没有守住。停止继续进入游戏，不回滚用户档案，不把新组合默认为已批准基线。本地旧APK/OBB/blob和三份历史档仍完整；全部2116/1809离线验证仍针对旧460.1输入，**不代表设备新OBB已解析或验收**。

新增[漂移证据组](../evidence/reference-drift-2026-11-13.json)保留前后组合；新设备OBB只归档到忽略目录，不覆盖旧输入；归档SHA匹配后已force-stop启动器，防止继续后台改写，未清数据。后续P01先建立隔离且能控制自动更新的参考实例/副本，明确最终对照组再采样。启动器截图及hash变化不证明九类联网服务可用/不可用，也不是游戏对照样本。

Mac门槛仍需含已审阅源码的真实提交及运行ID。存档实际间歇失败仍缺占用者/栈证据；Task1通过不自动关闭Task8。P04资源/PAM/音频、P05首个真实样板、P10语义迁移、P11产品流程、P12九类联网调查及P13/P14全量发行条件继续开放。

## 6. 本轮计划裁定

保留八个Task与81工作包稳定ID。Task1本地通过、仅保留回归；先修Task5两个新回归，再做Task2合法file身份、Task3真实原字段凭据、Task4OBB/入口绑定、Task6统一交点。**P01.1新增参考漂移隔离门槛，在进一步APK玩法采样前关闭**；独立C++修复无需等待。Task7/8继续各自证据门槛。样板只需所选入口/演员/模块切片闭合，不能因全量引用尚未核完就停止取证。
