# 原生复刻第二轮检测与审核

> 历史快照：其后已有新增修复与边界问题，最新状态见[第三轮审核](2026-11-11-native-third-audit.md)。本轮 13/13、19/19 的结果不能当作当前工作区全绿证明。

日期：2026-11-11（Asia/Shanghai）。对比[第一轮审计](2026-11-11-native-progress.md)。HEAD 仍为 `abcca37fde3fd06b01856779d43c65dc0885280c`；本次检查的是其后的未提交工作区，不是已发布版本。

## 结论

第一轮发现的 **F01、F02、F03、F11 四项具体缺陷已修复并通过对应内部验证**：植物显示越界、通关始终写首关、两个模式提前判胜、实体 ID 分配不一致。其余九项有部分进展，仍未达到验收条件。不能继续沿用“所有旧问题未修复”的第一轮结论，也不能将当前测试通过解释为完整复刻完成。

**本轮逻辑 CTest 13/13、桌面 CTest 19/19、索引 unittest 6/6 全通过。** 但额外探针与独立源码审阅仍确认奖励卡 UI、复制雷占位、轨道段选择、射击时序和 Boss 范围伤害等缺陷。当前不适合发布为完整可玩版本。

## 重新执行的证据

| 检查 | 本轮结果 | 验证边界 |
| --- | --- | --- |
| `cmake --build build/native --config Release` + CTest | 13/13 通过 | 新增 targeting / mode_objectives / level_progress |
| `cmake --build build/desktop --config Release` + CTest | 19/19 通过 | 新增实际种下 11 类植物的渲染用例；仍不是完整玩家流程测试 |
| `python -m unittest discover -s tools/obb -p test_level_index.py -v` | 6/6 通过 | 原始目录与别名索引回归 |
| 逐关实际构造、开战并推进一帧 | 1806/1806 成功，0 初始化异常 | 不代表关卡能完整通关或规则已还原 |
| 第一轮 Boss 反例重跑 | HP=10000、active=true、won=false | 该提前判胜问题已关闭 |
| 第一轮罐子反例重跑 | 20 个罐子未开、won=false | 该提前判胜问题已关闭；普通占位波也已清除 |
| 奖励卡探针 | bonkchoy 卡已创建，selected=false；底层 plant() 成功，UI 选择条件不成立 | F04 只修好了底层，玩家界面仍阻塞 |
| 复制雷占位探针 | 来源雷种植/技能均成功；43 tick 后有 2 个复制雷与未开罐重叠 | F12 尚未关闭 |
| `cowboy_12` 轨道探针 | 同列 5 原始两车行坐标 [0,3]，运行时为 [0,1]，均绑定轨道 [0,1] | 下段 [3,4] 没有得到正确矿车 |
| 连发探针 | gatling 配置间隔 6 tick；首次开火时 4 颗已同时存在 | burst_interval 字段未真正驱动发射计时 |
| Boss 邻行爆破探针 | beach_19，Boss 行 3 / x=6.5；樱桃行 2 / 列 5 种植成功，爆炸后 Boss 仍为 10000 HP | 范围伤害对普通僵尸和 Boss 使用不同竖直规则 |
| 原生技能配置探针 | 发射技能后第 +2 tick 已有第一颗豌豆 | 可配置 warmup 并未写入实际出货数据 |
| 11 类植物渲染图 | 已查看 `build/desktop/plant-palette.bmp` | 类型绘制安全和基础排布可见；仍是程序占位美术 |
| GitHub Actions 查询 | 最新成功仍为 run 42929528070 / abcca37 | 当前修复没有新的 macOS 构建证据，旧 DMG 不包含它们 |

本轮输出在 `build/native/reaudit-{build,tests,levels,probes,probes-build}.{log,json}` 和 `build/desktop/reaudit-{build,tests}.log`（以实际存在的扩展名为准）。独立探针源码与构建在 `build/progress-reaudit-probes/`。已记录 41 个源码/数据/测试文件指纹，并确认检查期间这些文件没有改变。[机器记录](2026-11-11-native-reaudit.json)

macOS 沿用用户约定：构建、镜像、架构与包内容验证，不要求启动应用。本轮未发布或打包当前工作区。

## 第一轮发现逐项复核

| 编号 | 本轮状态 | 具体变化与尚未满足的条件 |
| --- | --- | --- |
| F01 | 已修复具体越界问题 | 11 分支样式 switch 与真实 11 类种植渲染通过；原版美术和完整 UI 不在本项关闭范围 |
| F02 | 已修复实际关卡记录问题 | UI 调用 `recordBattleWin(world,index)`；多世界、幂等和同进程并发用例通过。跨进程写入仍为最后写入者覆盖，未作为本项新增验收结论 |
| F03 | 已修复两个反例 | Boss 存活/罐子未开阻止普通波判胜，砸罐清空占位波。后续复杂保护/挑战目标仍需独立实现 |
| F04 | 部分修复 | 新奖励 Card 和免费种植 API 已有；selected=false 仍被界面拒绝，见 R01 |
| F05 | 部分修复 | parsed/initializable/mechanism/compared 四层字段已出现；mechanism 仍由短名单推导，见 R02 |
| F06 | 部分修复 | 引入列坐标和轨道行范围，但段选择错误，10 个覆盖层中 7 个为回退布局；仍为自动碾压，缺承载植物与玩家控制 |
| F07 | 部分修复 | 布局条目 44 个，现有 1345 个罐单元、27 个收集物单元，939 个单元带 origin 转换标记。部分过去被丢弃的内容恢复为替身；仍有四处截断，见 R03。origin 标记不等于原始行为已还原 |
| F08 | 部分修复 | spawn_delay 入队、保留列种植限制、阶段暂停已接入；fall_time 仅写日志，非召唤攻击过滤、波点除 400 和身份回退仍存在 |
| F09 | 部分修复 | 多行、减速、穿透及火炬条件字段已接入；连发计时和伞叶阵营规则存在问题，见 R04/R05。僵尸专属状态仍缺 |
| F10 | 部分修复 | 抛射、回旋、喷雾和爆破已有同排 Boss 伤害路径；邻排爆破未覆盖，见 R08。尚不能等同于统一受击系统完成 |
| F11 | 已修复分配不一致 | Boss、波次、罐子、召唤统一使用 `nextZombieId_++`；针对性用例通过 |
| F12 | 部分修复 | 手动种植不能覆盖未开罐；飞行复制体已通过植物容器占位。但复制选位仍忽略罐子及 Boss 保留列，见 R07 |
| F13 | 部分修复 | 可配置 delay_ticks 生效，测试注入 30 tick 通过；实际 peashooter 配置没有该字段。源雷结束 92 tick 证据仍不闭合，见 R09 |

## 本轮需处理的发现

| 编号 | 优先级 | 文件位置 | 影响及修复验收 |
| --- | --- | --- | --- |
| R09 | 部分修复 | `plantfood_test` 增加 `runShippedBurst`（直接读出货配置，验证首发起始窗口与 60 发）；证据文档按「PAM 帧/片段时长/事件 tick/finish/出货值」分层；`delay_ticks` 仍为 0 且明确标注未验证，92 帧维持待核验（豌豆 PAM 受 RSB 字典压缩阻塞） |
| R02/R03 | 部分修复 | `level_requirements.json` 保留每关包路径、文档摘要与模块需求，`mechanism` 只由需求与实现共同决定（1,225 声明 / 1,183 被拦，1,753→585）；罐子生成器不再切片，4 个内容多于网格的预设改为显式阻塞并记入报告 |
| R01 | P1 | [battle_screen.cpp](../../native/src/battle_screen.cpp:376)、[battle.cpp](../../native/src/battle.cpp:533) | 动态奖励卡 selected=false，UI 只接受 selected=true；后台免费种植测试绕过了玩家路径。必须用真实选择入口完成“破罐→点击奖励卡→落地种植”，不能只直接调用 plant() |
| R02 | P1 | [catalog.cpp](../../native/src/catalog.cpp:425)、[main.cpp](../../native/src/main.cpp:61) | 报告 mechanism=1753、Boss mechanism=69，但未加载完整原版模块需求，合成/替代内容及未消费动作也未阻止通过。该数值不可信，不能当作机制完成数；与 compared=0 一起如实保留原始输出，修复推导规则 |
| R03 | P1 | [generate_vase_layouts.py](../../tools/generate_vase_layouts.py:184)、[生成报告](../evidence/vase-layouts.md) | 四处数组截断：egypt_57 30→15、future_54 37→35、future_65 36→35、heian_28 37→35。需保留原始 Count/排除格语义与全部内容，解释其映射冲突；不能直接丢弃或随意扩格 |
| R04 | P2 | [battle.cpp](../../native/src/battle.cpp:184)、[battle.cpp](../../native/src/battle.cpp:909) | burst_interval 只读未用；一次生成全部弹体并把后续弹体向后挪。需按 tick 调度，从相同炮口分时产生弹体，测试逐发生成时刻，不能只测命中总数 |
| R05 | P2 | [battle.cpp](../../native/src/battle.cpp:1064)、[behavior_test.cpp](../../native/tests/behavior_test.cpp:414) | 玩家伞叶拦截玩家卷心菜；测试反而断言这种友方弹体消失。先区分弹体阵营和类型，再验证敌方抛射被拦、友方攻击正常通过，覆盖范围按原版取证 |
| R06 | P2 | [battle.cpp](../../native/src/battle.cpp:253)、[generate_railcarts.py](../../tools/generate_railcarts.py) | 同列第一段轨道被强行绑定；cowboy_12 下段车被移到上段。需按列和原始行共同匹配，歧义/缺失明确报告；不可把 7 个虚构回退布局算作原版轨道覆盖 |
| R07 | P2 | [battle.cpp](../../native/src/battle.cpp:798)、[battle.cpp](../../native/src/battle.cpp:508) | 复制体选位只看植物，能压住未开罐并阻止破罐，也绕过 Boss 保留列。使用统一棋盘可放置规则；空位不足不得覆盖其他对象 |
| R08 | P2 | [battle.cpp](../../native/src/battle.cpp:879)、[battle.cpp](../../native/src/battle.cpp:1259) | 爆破对普通僵尸允许邻排，对 Boss 却要求同排。按相同空间形状计算相交，测试邻排/边界/范围外，不只测同排 |
| R09 | P2 / 验收阻塞 | [plantfood.json](../../content/native/plantfood.json:3)、[时序证据](../evidence/plantfood-timing.md) | 可配置机制不等于原版参数已填：出货延迟仍为 0，原生已证实需等 PF_on。源雷 92 的确定性描述与开放项互相矛盾；PAM 时间轴标签不能单独证明原生 finish 回调何时触发 |

P1 是当前交付阻塞项；P2 必须在对应机制完成验收前解决。本轮仅检查和规划，未修改这些运行时代码或生成数据。

## 证据准确性复核

- 本地 `pf-pam-timing.json` 六条记录的主 sprite events 数分别为 6、25、17、28、5、10，不是“全部为空”。旧文档中的解码失败描述属于历史记录。
- 能解出 `plantfood_off` 和下一标签，不能据此证明源雷顺序执行下一段；`plantfood2` 是复制体落地的升起段。还需追踪原生计时器、PAM 播放器及 finish 分派。
- 原版已确认的 PF_on 等待存在，与其精确时长是两项事实。不能把向日葵或土豆雷的片段时长当作豌豆射手参数。
- 当前 35/43/51 是配置与内部测试使用的值。PAM 绝对帧号差、片段实际播放时长和 STOP/切换处理应分别记录，不能称为本机“运行时观测”。目前没有同版动态采样依据。
- 内部生成的 API/CLI 相同轨迹依然只证明一致性。对错误规则新增同义断言，会让测试全部通过而行为仍错；伞叶用例是本轮的具体例子。

## 后续顺序

按[复审后的下一批计划](../superpowers/plans/2026-11-11-next-parity-batch.md)处理玩家输入闭环、棋盘占位、错误战斗语义、轨道数据匹配及可信覆盖统计，再完成技能原生回调证据。通过这一批后回到[整体计划](../superpowers/plans/2026-11-11-complete-replica-plan.md)的首关样板、原版资源、通用机制、产品流程、联网与发行阶段。已经确认修复的四项不再重复实施。
