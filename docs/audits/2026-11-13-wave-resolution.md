# 波次解析审计（2026-11-13）

> **后续独立复验修订：** 本文是实施时的计数与解释。[同日再审核B04](2026-11-13-native-reaudit.md)已复现引用对遍历遗漏、共享manager动作错文档及原值丢弃；仅改审计内遍历即有1708关分类变化。因此“只有1关声明可达”不是原版事实，Task3仍部分完成。原计数作为历史保留，不以此接入运行时。

本轮按 `docs/superpowers/plans/2026-11-12-post-handoff-audit-plan.md` 的 Task 3 重写
`tools/obb/wave_layouts.py`：manager 只能来自关卡自己的 `Modules` 声明链，动作只能经
`PackageGraph.resolve` 得到状态，出货字段保持原始 JSON 类型。旧实现在每个文档里扫描
第一个 `WaveManagerProperties`、用字典按别名取第一条候选、并把 `Row` 强制 `int()`，
这三件事都会把「读不懂」变成「猜一个」。

## 计数与来源

- 输入：`docs/evidence/obb/composite-shell.bin`
  （`blob_sha256 1811fffe…dc1140`），解码器
  `docs/evidence/obb/rton_decode.py`（`decoder_sha256 0182f7e8…5fa33a`），
  关卡身份来自 `content/native/entrypoints.json`（1,809 条）。
- 文档 2,116 篇全部解码；`PackageGraph` 的命名空间按归档路径 stem 建立。

## 结果

| 指标 | 旧口径 | 本轮 | 说明 |
| --- | --- | --- | --- |
| 关卡 | 1,809 | 1,809 | 与入口表一一对应 |
| 有 manager 计划 | 1,713（扫描首项） | 1,713 = 声明命中 1 + 单一候选 `planned_scanned` 1,712 | 仅有 1 关的 manager 真在声明链上；其余是「唯一候选」，状态显式标为扫描 |
| 无 manager | 96 | 96 | 文档里没有 `WaveManagerProperties` |
| 多 manager 未决 | 未统计 | 0 | 本轮没有出现同关多个 manager |
| 动作解析 | resolved 未分状态 | resolved 29,765 / ambiguous 40 / missing 12 | 40 条歧义不再被首项掩盖 |
| 未处理动作类 | 8,140 | 8,229 | 差额来自 40 条歧义与 12 条缺失现在按动作分别记账，不再归入「已解析但未处理」 |
| 僵尸别名 | 781 | 781 | 桌面旧注册表已知 19 |
| 身份缺口 | 未记录 | 官方共享 1,127 + 局部 297 | 见 `docs/evidence/actor-identities.md` |

`frontyard_1`：`WaveCount 6`、`FlagWaveInterval 6`、`WaveSpendingPoints 50`，
`Wave1` 两只 `tutorial`（引用 `RTID(tutorial@ZombieTypes)`）、`Wave5` 带
`AdditionalPlantfood=1`（number）且出现 `Row "5"`（string，保持出货形态）。

## 为什么 1,712 关是 `planned_scanned`

这些关卡的 `LevelDefinition.Modules` 解析后没有任何一条链到达
`WaveManagerProperties`：manager 与关卡同文档并列存在，但没有声明引用指向它。
按计划要求「多 manager 条件未核实要保留候选，不选扫描第一项」，这里既没有多候选，
也不能把并列存在说成声明，因此：

- 该关仍产出计划（否则丢掉全部原始波次证据）；
- 状态写 `planned_scanned`，并在记录里保留 `manager` 的文档/对象/归档路径；
- 报告与测试都要求 `undeclared_manager` 这个含混状态不出现。

要把它升级成 `planned`，需要先找到 `LevelDefinition` 与 manager 之间的真实引用
（可能在 `LevelModule` 的字段里，也可能是运行时按命名约定查表），这属于 P03 后续取证，
不能用「同文档唯一」代替。

## 未接入运行时

`content/native/waves.json`（schema 2）仍是证据而非运行时数据：`wave_manager` 合同在
`content/native/capabilities.json` 里保持 `data_only`，直到动作类、身份映射与
放怪时序都能与出货字段对齐。C++ 端不读取该文件。

## 复现

```powershell
python tools/obb/wave_layouts.py
python -m unittest tools.obb.test_wave_layouts
```

合成用例覆盖：同包同名动作（歧义）、跨包共享 manager（可达）、声明的循环引用（终止）、
同文档两个 manager（未决）、无声明单一候选（`planned_scanned`）、布尔/小数/字符串/空行
（保持类型与 `row_kind`）。
