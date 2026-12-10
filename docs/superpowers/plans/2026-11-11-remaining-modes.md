# 剩余两种模式（砸罐子、Boss）实施计划

> 第二轮状态：植物渲染、真实进度、两个提前判胜反例和 ID 分配已修复；奖励卡 UI、内容截断、轨道、角色与 Boss 语义仍待补。下文为历史实施记录，当前以[第二轮审核](../../audits/2026-11-11-native-reaudit.md)和[下一批计划](2026-11-11-next-parity-batch.md)为准。

> 2026-11-11 审计修订：本文件记录基础实现过程，模式尚未完成高精度验收。已发现渲染越界、普通波抢先判胜、错误通关写档和不可用奖励卡；布局/召唤也存在删改与近似。后续以[进度审计](../../audits/2026-11-11-native-progress.md)及[完整计划](2026-11-11-complete-replica-plan.md)为准。

基线：`feature/native-client` 上的原生客户端，1,809 关内容已导入，`--audit-levels` 报告 1,806 关可开局。

## 状态

| 步骤 | 状态 | 说明 |
| --- | --- | --- |
| 1. 种子行为补齐 | 基础实现，待校正 | 七类通用行为及夜晚；缺逐身份能力，矿车与原版规则不符 |
| 2. 覆盖率审计 | 初始化检查通过 | 1,806 / 1,809 实际构造、开战、一帧通过；不代表机制完整 |
| 3. 原始规则取证 | 已有静态成果 | 2,116 文档、部分 Boss/罐子/轨道参数；原始引用、运行时行为仍有待核验项 |
| 4. 砸罐子模式 | 基础实现，存在缺陷 | 当前 44 个布局；39 个布局有卡组外奖励，缺失内容及模式目标待补 |
| 5. Boss 模式 | 基础实现，存在缺陷 | 69 个配置；普通波抢先判胜、非召唤动作与时序等待补 |

## 1. 种子行为（已完成）

实现位置 `native/src/battle.cpp`：

- `lob`（28 种）：飞行 54 帧（0.9 s），落点按目标 id 追踪，目标死亡时退回 0.45 格溅射选最近者。
- `spike`（11 种）：同格 0.5 格内全部僵尸受伤，僵尸踩过不啃食。
- `boomerang`（3 种）：6 格/秒往返，去程与回程各命中一次（`struck` 去重），回到出手点消失。
- `instant`（13 种）：`splash >= 9` 视为整行，否则按行列半径结算，结算后自身消失。
- `chomp`（5 种）：前方 1.2 格首只，吞下即 1800 伤害，种下即可咬。
- `fume`（1 种）：前方 4 格整段伤害。
- `support`（10 种）：豌豆越过火炬树桩时点燃，伤害翻倍，事件 `pea_ignited`。

矿车：`extra.minecarts` 指定的行生成矿车，僵尸进入 0.2–2.0 格触发，5 格/秒碾压同行，跑到尽头回到轨首等待 5 秒。

夜晚：`extra.night` 为真时关闭天空阳光，仍保留向日葵与叶绿素掉落。

验收：`native/tests/behavior_test.cpp`（CTest `seed_behaviors`）逐帧断言起飞/落地间隔、地刺节奏、往返双命中、爆破范围、啃咬、喷雾与夜晚规则。

## 2. 覆盖率

`--audit-levels` 现状：

```json
{"levels": 1809, "playable": 1806, "blockers": {"boss": 2, "vasebreaker": 1}}
```

阻塞项说明：`boss` 依赖 zomboss 的行为数据；`vasebreaker` 依赖罐子布局与内容表。两者都不在关卡 JSON 中，只能从原始包取证。

## 3. 原始规则取证

- APK：`libPVZ2.so` 已 strip，仅有 zlib 与 54 个 `.rton` 表名；`classes.dex` 真实内容只到 2.29 MB，其后是加密载荷 `dexdata0`，Java 层不参与关卡解析。
- OBB：外层 RSB v4，数据区 4,309 个 `pgsr` 块；组 `PACKAGES_CompositeShell` 的子组是 zstd 压缩的 23,191,552 字节，含 2,116 个 `BTRT` 文档，无加密。
- 结论：容器格式、压缩方式、文档边界均已确定，剩下的是 RTON 对象图解码与字段映射。

取证产物：`docs/evidence/apk-analysis.md`、`docs/evidence/obb-analysis.md`、`docs/evidence/rton-findings.md`（解码进行中）。

## 4. 砸罐子（已完成）

引擎侧：`Battle::Vase`（`row`/`col`/`plant`/`zombie`/`broken` 与僵尸数值快照）、`breakVase(row, col)`、罐中种子免阳光免冷却的种植路径、`vase_broken` 事件、界面绘制与点击、回放动作 `break_vase`。

数据侧：`tools/generate_vase_layouts.py` 用关卡 `extra.package`（`pkg_NNNN` → RTON 文档号）定位 `VaseBreakerPresetProperties`，按 `MinColumnIndex`/`MaxColumnIndex` 与 `GridSquareExcludelist` 生成格子，再按 `Vases` 的 `Count` 填充内容，写出 `content/native/vases.json`。报告见 `docs/evidence/vase-layouts.md`。

已知近似（记在报告里，不隐去）：目录只有 55 种僵尸与 147 种植物，原始预设里缺失的僵尸按最长 id 前缀回退（否则 `basic`），缺失的植物整只跳过，`CollectableTypeName`（叶绿素）暂不建模，因此部分关卡的罐子数少于格子数（例如 `beach_69` 27/30）。

验收：`seed_behaviors` 覆盖布局确定性、空格不破、重复破罐失败、种子免费种下不扣阳光、僵尸罐释放正确类型、事件计数与破坏次数一致；`level_support` 断言有布局的砸罐子关必须可开局、无布局的必须被 `vasebreaker` 阻塞。

## 5. Boss（已完成）

引擎侧：`Battle::Boss`（`row`/`x`/`hp`/`stage`/`active`/`defeated`/`nextActionAt`）、`updateBoss()`、`summonBossZombies()`、`damageBoss()`。阶段切换按 `hit_points` 推进并重置动画速率与眩晕；召唤间隔在 `idle_min..idle_max` 内抽取，动作按 `weight` 加权；召唤的僵尸名经 `resolveZombieType()` 映射到注册表，映射失败时回退到关卡世界名或 `basic`。事件：`boss_spawned`、`boss_stage`、`boss_summoned`、`boss_damaged`、`boss_defeated`。击败 Zomboss 直接判胜，不等待波次耗尽；射手会把 Boss 当作目标，否则不会开火。

数据侧：`tools/generate_boss_configs.py` 用 `extra.package` 定位 `ZombossBattleModuleProperties`（mech、出生格、保留列、死亡格），再按 mech 别名在全局索引里找 `ZombieZombossMech*GoonProps` 的阶段表与 `ZombieDropZombiesOnBoardActionDefinition`/`ZombossSummonActionDefinition` 召唤动作，写出 `content/native/bosses.json`。报告见 `docs/evidence/boss-layouts.md`。

已知近似（记在报告里，不隐去）：wave 型召唤的波点按 `points/400` 换算成数量（截断 1..12），drop 型直接用 `MinSpawn`/`MaxSpawn`；原始数据里越界的行列提示按 0..4 / 0..8 截断；`kongfu_51` 的 `zombossmech_blade` 没有通用阶段表、`mausoleum_40` 的文档没有 Boss 模块，两关保留阻塞。

验收：`seed_behaviors` 的 `runBoss` 用 `beach_19` 把阶段血量压到 60/80/100 并清空召唤，断言 `boss_spawned` 一次、至少一次 `boss_stage`、`boss_defeated` 一次、结算为胜；`level_support` 断言有 `bosses.json` 条目的 Boss 关必须可开局、缺条目的必须被 `boss` 阻塞；`boss_level_frame` 用 `--play-level-smoke beach_19` 覆盖首帧渲染。

## 待取证（不猜参数）

- 砸罐子罐子数量与内容权重；
- zomboss 血量与阶段阈值已取得（`bosses.json`），剩余为技能冷却与召唤落点动画的原版对照；
- 两者与原版录像的画面对照。
