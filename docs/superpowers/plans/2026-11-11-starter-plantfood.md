# 前院四种植物叶绿素实施计划

> 2026-11-11 审计：已有基础代码和内部回归，尚未完成同版时序对照。射手 PF_on 等待、源雷结束回调和复制选位概率仍需校准；不得仅按当前测试判为已完美复刻。后续任务见[完整计划 Task 5](2026-11-11-complete-replica-plan.md)。

基于已完成的叶绿素掉落、拾取和事件回放，继续完成向日葵、豌豆射手、坚果和土豆雷的技能。参数来源固定为 26.10.1 APK/OBB，原版动画事件时刻需单独记录证据状态。

1. 核对原始植物类型、动作、Power 与弹体参数，把四种技能的原生配置放在 `content/native/plantfood.json`，通过现有 Catalog 入口加载。保留普通注册表原有字段。
2. 新增 `Battle::usePlantfood(row,col)`，验证目标和库存后原子消费，分种类结算产阳光、弹幕、护盾与分裂。记录技能开始、产生物和结束事件，覆盖失效目标、重复使用、空位不足和普通行为恢复。
3. 接入界面按钮与快捷键、目标选择、护盾和弹幕提示。`--replay-first` 支持 `apply_plantfood` 输入，完整战斗用例覆盖拾取、消费、技能效果及结算，随后构建开发 DMG。

## 状态

步骤 1、2 已完成；步骤 3 的界面、回放输入和战斗用例已完成，开发 DMG 仍走 macOS CI（本机无 Developer ID 签名条件）。`ctest` 在 `build/native`（7 项）和 `build/desktop`（10 项）全绿。

### 配置（`content/native/plantfood.json`）

| 植物 | 字段 | 值 |
| --- | --- | --- |
| sunflower | `sun_count` / `sun_value` / `sun_ticks` | 3 / 50 / `[35, 43, 51]` |
| peashooter | `projectiles` / `duration` / `projectile_damage` | 60 / 120 帧 / 20 |
| wallnut | `shield_health` | 8000（刷新不叠加） |
| potatomine | `duplicates` / `duplicate_flight` / `duplicate_start_ticks` / `duplicate_arm_ticks` / `food_duration_ticks` / `blast_radius` / `planting_ranges` | 2 / 60 帧 / 43 / 22 / 92 / 0.8789 / `[[6,9],[0,5]]` |

加载时校验：`sun_ticks` 数量必须等于 `sun_count` 且严格递增、单帧不超过 600；分裂起始帧不得晚于技能结束帧；半径必须为正。

### 事件契约

`plantfood_used`（含 `inventory`）、`plantfood_shield`、`plantfood_duplicate`（`armed=false`）、`plantfood_duplicate_landed`、`plantfood_projectile`（`damage=20`）、`sun_dropped`（`source="plantfood"`）、`plantfood_finished`。技能进行中 `foodEndsAt > tick` 时再次使用返回 `false`，不扣库存；飞行中的克隆同样拒绝。

### 验收

- `native/tests/plantfood_test.cpp`：四种技能逐帧断言。向日葵 +35/+43/+51 三次 50 阳光；豌豆 120 帧内 60 发、伤害 20、随后恢复普通射击；坚果掉盾后刷新到 8000 且满盾拒绝；土豆雷 +43 生成、+60 落地、+22 起爆、+92 重新武装，源雷不自动引爆；45 格满场时按 `emptySlots` 分裂到第 0 行。
- `native/tests/first_battle_test.cpp`：整局脚本拾取并施放一次叶绿素（向日葵三帧），`battle` 场景写入可由 `replayFirst` 逐字节复现的 `battle.json/.jsonl`；`lost` 场景保持无防御必败。真实关卡 50 起始阳光下该脚本无法取胜，胜利结算改由 `reinforced` fixture（起始阳光 250，不写入回放）覆盖。

### 待取证

- 三个 `use_special` 帧与原版动画的对应仍是静态推断，需 26.10.1 录像对照后确认。
- 前院首关的经济强度：50 起始阳光、6 秒天空阳光下，脚本经济不足以清空六波；待原版录像确认后再校准波次或经济参数，而不是调整还原参数迁就脚本。
