# 同版原始数据交叉核对与依赖盘点

> 当日后续更新：ADB、雷电参考运行、ProcDump/CDB 等已配置并验证，见[环境记录](2026-11-11-reference-environment.md)。本文的工具缺口表是配置前快照；数据发现没有因此关闭。

日期：2026-11-11（Asia/Shanghai）。本轮重点为数据语义、来源范围和工具/信息条件，不是再做一次完整战斗审核。运行时构建仅重建审计程序并读取当前数据，未重跑完整 CTest，不能据此更新第三轮的测试通过率或宣称已修复其战斗问题。

## 结论

APK、OBB、独立解码工具和主要 C++/逆向工具已在本机。当前优先问题是**自制 RTON 解码器的语义错误及由此产生的派生数据问题**，不是原始 APK/OBB 不在手边。

从同一份原始 PACKAGES 流分别执行现有 `docs/evidence/obb/rton_decode.py` 与本地 PyVZ2 解码器：2116 个文档两者都能读完，但 **1817 个文档的结果存在语义差异**。新鲜执行的独立结果与已有 `work/obb_packages` 导出 **2116/2116 相符**。

这区分了两条数据链：旧的独立 JSON 导出可继续作为交叉依据；自制解码器及其 Boss/轨道/罐子/需求表派生结果须修复后重建。不能把所有历史原始索引一概判错，也不能因解码“没有报异常”就认为字段正确。

## 原始输入与复现方法

| 输入 | 本轮校验 |
| --- | --- |
| APK `PvZ 2 SHUTTLE v26.10.1.apk` | 48,005,393 B；SHA-256 `0b7a281f4a61a1c5b98b8e91a6ec237ca687a0aadd16b7057b1cbb0bf5d20adf` |
| OBB `main.460.com.ea.game.pvz2_shu.obb` | 2,095,579,136 B；SHA-256 `b0173af535fd0b596f2b928ff43f755482cc2b1498136d12c20f5405cf28f371` |
| 已提取 PACKAGES 流 | 23,191,552 B；SHA-256 `1811fffebf2a2d894cb55801e63228429c844eab1a0c02e5ebeff66e31dc1140` |
| 自制解码器 | `docs/evidence/obb/rton_decode.py`，直接读取上述原始字节 |
| 独立解码器 | 本地 `work/deps/pyvz2-main/OBBEdit/libraries/pyvz2rton.py`，repairFiles=False，重新解码同一字节 |
| 引用表示规范化 | 自制 `(scope,alias)` 与独立 `RTID(alias@scope)` 统一后再比较；数值不做修正以免掩盖差异 |

脚本与完整结果保存在 `build/data-crosscheck-2026-11-11.py`、`build/data-crosscheck-tag-cases.py`、`build/data-crosscheck-boss-projection.py` 及 `build/data-crosscheck/`。数值差异逐字段记录在 `value-differences.json`，不是只比较文件大小或格式化文本。脚本、输入指纹和关键结果见[机器记录](2026-11-11-data-crosscheck.json)。

## 数据发现

### D01：RTON 标签语义错误，P1

| 标签 | 当前自制解码器 | 正确语义 / 独立结果 | 影响 |
| --- | --- | --- | --- |
| `0x21` | null | 整数 0 | 列 0、行 0、禁用权重、零等待等被误判缺省 |
| `0x23` | null | 浮点 0.0 | 零浮点值被默认值覆盖 |
| `0x25` / `0x45` | 原始无符号 varint | ZigZag 有符号整数 | 负数、坐标、计数等发生符号/幅度错误 |
| `0x20` | unsigned int32 | signed int32 | 最小字节用例中 -1 被读为 4294967295；是否影响每个现有字段需按实际数据区分 |
| `0x84` | 吃掉后一个键和值，视为“带注释值” | 空引用 `RTID(0)` | 破坏本字段并丢失后一个真正字段 |

本轮实际语义差异计数：**71,884 个零值被读成 null；14,154 处整数值不同；10 个字段丢失；10 处其他值差异**。这是结构化比较计数，不是缺失资源数。

实际例子：doc2 的 `ArmorLayerHealth` -1/-2/-3/-4 被解为 1/3/5/7；doc2073 的 `Projectile=RTID(0)` 可被错换成下一个字段的 SpawnOffset，并丢失真正 SpawnOffset 键。六个最小字节样例也复现上述所有标签问题。

原作者的[RTON 格式表](https://github.com/h3x4n1um/RETON)列出零值及有符号数标签；[PyVZ2 作者实现](https://github.com/nineteendo/pyvz2/blob/main/OBBEdit/libraries/pyvz2rton.py)给出 ZigZag 与 `0x84` 空引用映射。两者作为格式交叉依据；同版游戏的字段生效规则还需原生代码/动态样本验证。

**状态：已修复（2026-11-11 晚）。** `docs/evidence/obb/rton_decode.py` 的标签派发已改成上表的正确语义，并新增 `Ref` 表示三种 `0x83` 引用与 `0x84` 空引用（空引用不再吃掉后一个键）。六个最小字节夹具见 `tools/obb/test_rton_decode.py`（`cases=6 failures=0`），修复前六条全部失败。全量复核用 `tools/obb/compare_rton.py`：2,116/2,116 篇可解码，与独立解码器逐字段比较 **mismatched=0、differences={}**（原为 1,817 篇不同）；指纹与报告写入 `build/rton-compare.json`。下一项 D02 仍需重算来源哈希。

### D02：关卡需求表哈希范围错误，P1

当前 `content/native/level_requirements.json` 有 1809 条记录，但其 SHA-256 **0/1809 匹配对应的对齐文档槽位，1809/1809 匹配从该起点向后截取的 4 MiB 窗口**。原因是 `tools/obb/level_requirements.py` 将解析用窗口直接拿来哈希。

此处发现的是哈希范围不符合“单文档”含义，并非原包损坏。后续须同时明确原目录文件范围、对齐槽位、DONE 有效载荷与规范化语义摘要，不能混用。

**状态：已修复（2026-11-11 晚）。** `tools/obb/level_requirements.py` 重写为按对齐槽位取 `offset/length/sha256`，并单独记录 `payload_length/payload_sha256`（只覆盖 `DONE` 之前的有效字节），`hash_scope` 固定为 `aligned-slot`。C++ 侧 `LevelRequirement` 增加这四个字段，加载时拒绝 `hash_scope != "aligned-slot"` 或摘要不是 64 位十六进制的记录，`level_support_test` 逐关断言槽位长度与载荷摘要。

### D03：需求提取漏掉原始引用，P1

需求表主要按对象类名后缀提取，没有完整遍历 `LevelDefinition.Modules` 的同包及共享别名引用。584 条记录的 modules 为空。

在本轮**直接 Modules 引用、同包/LevelModules 命名空间且目标唯一**的核对范围内，需求表漏记了传送带 `ConveyorSeedBankProperties` **346 关**、轨道 `RailcartProperties` **196 关**、潮汐 `TideProperties` **76 关**等原始声明。预摆、胜负条件、保护/挑战等也存在缺口。不同于历史“本地类定义数”，这里不把未引用或未唯一解析的类计入此分子。

新 C++ 审计已经读取需求表，属于改进；但输入需求尚不完整，不能据此确认 mechanism 数。当前审计程序输出：parsed=1809、initializable=1802、mechanism=585、compared=0；**585 仍不构成已核实机制完成数**。

**状态：已修复（2026-11-11 晚）。** 生成器现在遍历 `LevelDefinition.Modules` 的 `[scope, alias]` 引用，先查本包别名表，再查 `LevelModules` 共享表（doc234/doc2112），最后回退到全库别名表；每条引用记录 `alias/scope/objclass/tag`，无法解析的 30 条单独写入 `unresolved` 而不丢弃。模块类别由 39 增至 **118**，声明模块的关卡 1,805 条，传送带 346、轨道 200、潮汐 77、保护目标 293、Boss 战 70 全部回到表内。

### D04：零值错误已影响具体派生结果，P1

- `cowboy_12` 原始 Railcarts 有 **7 台车、7 段轨道**；当前覆盖层只有 **6 台、6 段**。被漏掉的是 `{Column:0,Row:2}` 及列 0 轨道：0 被解成 null 后被生成器跳过。已有“列 5 双段绑定修复”并不能补回列 0。**已修复**：解码器改正后重生成，`content/native/railcarts.json` 的 `cowboy_12` 恢复 7 车 7 段（含列 0），`kongfu_35` 同样补回列 0 车与轨道。
- 将独立解码结果的引用表示适配为现有生成器格式，并沿用同一 Boss 投影算法，69 个 Boss 覆盖层中 **9 个结果变化**。例如 zero weight 被当前链路变为 1，zero idle 变为 1 秒。该核对仅隔离输入解析影响，不证明其余 60 个 Boss 已完整还原。**已按新解码器重生成**：`bosses.json` 9 条变化，`frontyard_67` 的 `idle_min/idle_max` 由 1.0 变回 0.0，其余为同类零值/权重修正；Boss 覆盖层仍是 69 条（`kongfu_51`、`mausoleum_40` 保持阻塞）。
- 轨道只生成了旧目录标记的 10 关，其中 7 关仍为回退；原始直接引用统计包含 196 关轨道。完整范围应从原版需求图确定，不能由旧 `extra.minecarts` 标记决定。

### D05：四个罐子冲突已改为阻塞，语义仍待确认

当前生成器已不再截断后发布布局，这是比上一轮的改进。覆盖层由 44 变为 **40**，`vasebreaker` 显式阻塞由 1 变为 5；合计 7 条初始化阻塞（Boss 2、罐子 5），初始化分类相应由 1806 变为 1802。

独立解码结果仍确认以下静态冲突：egypt_57 内容 30 / 按当前边界计算 15 格；future_54 为 37/35；future_65 为 36/35；heian_28 为 37/35。这里需确认原版 Count、区域、黑名单及实际生成规则，不能擅自扩格，也不能把“阻塞增加”当作新丢了原版文件。其余布局仍有 origin 替代，未等同原始角色行为。

### D06：首批植物普通属性也未完全对齐

**状态：已定位（2026-11-11 晚），切换待重录回放。** 用修正后的解码器提取出货基线（`tools/obb/plant_defaults.py` → `docs/evidence/plant-defaults.json`）：`SunflowerDefault` 成本 50 / 300 HP / 包冷却 5 / 太阳动作 32–36 s / `SunProducer50`；`PeashooterDefault` 成本 100 / 300 HP / 1.35–1.5 s 发射 `PeaDefault`；`WallnutDefault` 4000 HP + `Shield8000`；`PotatomineDefault` 成本 25 / 300 HP / 包冷却 20 / `TimeUntilArmed` 15 s / `TwoDuplicates`。对照表与「为何暂不切运行值」见 `docs/evidence/plant-numbers.md`：向日葵 24 s/25 与坚果 4000/8000 中的后者、矿雷 2 个复制与豌豆 1.35 s 已对齐；向日葵间隔与产量、豌豆 30 vs `PeaDefault` 20、矿雷 14 vs 15 仍需一次带重录回放的切换。

| 字段 | 当前桌面注册表 | 独立核对的 OBB 默认属性 |
| --- | --- | --- |
| 向日葵普通产阳光 | 每 24 秒，25 阳光 | 动作间隔 32–36 秒；SunProducer50 的 Amount=50 |
| 豌豆普通单发伤害 | 30 | PeaDefault.BaseDamage=20 |
| 豌豆普通间隔 | 固定 1.35 秒 | 动作区间 1.35–1.5 秒 |
| 土豆雷普通武装 | 14 秒 | TimeUntilArmed=15 秒 |

四种植物的价格、基础 HP、包冷却本轮对应一致。向日葵实际使用自定义 `PlantLittleSunflower`，因此上表默认值差异要结合 SHUTTLE 补丁、等级/关卡覆盖再校准，不能把默认表直接称为最终运行表现。

技能中 3×50、60 发/2 秒、20 伤害、8000 护盾、两复制体等有静态/原生证据；射手 PF_on 和源雷 92 tick 的最终回调仍缺完整证据。共享表有 319 条 PlantType、1127 条 ZombieType 记录，包含变体/隐藏项，不能当作玩家可用角色数；原生 147/55 条旧注册表的身份映射仍须扩充。

## 当前工具、信息和实现缺口

| 类别 | 实际状态 | 何时需要 |
| --- | --- | --- |
| APK/OBB、两份关键 ELF、独立 JSON | 本机齐备，已校验来源；无需重新提供同一原包 | 可立即修复解析、重建和静态核验 |
| Craft Anything / Ghidra / Java | Craft 0.6.0、Ghidra 12.1.4 目录、JDK21 可用 | 当前逆向工具基础已具备 |
| C++ 构建与安装工具 | MSVC、随 VS 的 CMake、Inno Setup 可用；CMake 仅未加 PATH | 不应重复安装 CMake 来解决当前数据问题 |
| ADB | Craft `engines-adb-check` 也确认 available=false，不只是 PATH 查不到 | 连接真机、部署同版 APK/OBB、录屏/logcat/文件核对前补 Platform-Tools |
| 原版运行环境 | 未确认可运行同版 APK 的设备/模拟器；本机固件虚拟化仍为 false；APK 仅 arm64-v8a | 动态玩法/表现、原生回调及服务流程验收前需要。优先可用 ARM64 真机，或先验证兼容性的模拟器，不能只假定 x86 镜像可运行该包 |
| 崩溃取证工具 | 未发现 cdb/ProcDump，常规 Windows SDK Debuggers 目录为空 | 处理第三轮未定位的进度测试异常时，需要转储捕获及分析手段；线程诊断可先做 |
| 动态参考信息 | 缺可重跑的同版输入、录像/音频、关卡/等级/难度/装扮、APK/OBB/实际补丁组合记录 | 完成“高精度对照”的必要信息。首批优先四技能、四个罐子冲突、cowboy_12、首关结算 |
| 原版测试档 | Python v2/v3 档已知；Android 新档/进度档/各模式解锁档及导出格式未取得 | 进度、解锁、奖励和安卓档兼容验收前需要 |
| 联网信息 | 登录/云档/活动的实际玩家入口、协议、桌面接入资格和测试身份未完整确认 | 有入口及支持条件后再接入；既不能提前标已支持，也不能提前标不可接入 |
| 同版资源与表现 | 原始资源在本地包中，缺完整 ID/图集/PAM/字体/音频映射和原生播放实现 | 属于后续提取与实现任务，不要求用户另找替代美术 |
| macOS 开发打包 | 既有 Actions 可用；最新成功仍为 abcca37，未包含当前工作区 | 当前数据修复提交后重建 DMG；继续不做应用启动测试 |
| 正式分发凭据 | Developer ID/公证等未取得当前可用配置记录 | 正式 macOS 发行前准备，开发 DMG 阶段不依赖它 |

可补工具的官方入口：[Android Platform-Tools（含 ADB）](https://developer.android.com/tools/releases/platform-tools)、[模拟器加速条件](https://developer.android.com/studio/run/emulator-acceleration)、[Microsoft ProcDump](https://learn.microsoft.com/en-us/sysinternals/downloads/procdump)。本轮没有安装工具或修改固件设置。

网络环境另有一项已核实变化：旧的本地代理 `127.0.0.1:7897` 当前拒绝连接；去掉该命令的代理后，GitHub 查询成功。因此当前不缺 GitHub 账号访问，后续命令不要沿用失效代理配置。

## 下一步

采用[数据可信度优先实施计划](../superpowers/plans/2026-11-11-data-fidelity-recovery.md)。解析/来源修复、无损重建、需求图和静态差异检查可立即开展，不必等待新设备。动态设备、测试档与联网资料在对应验收阶段补齐。原版某字段能否从本地数据继续解析，应先核对字节和引用，不能直接转化为向用户索要“缺失文件”。
