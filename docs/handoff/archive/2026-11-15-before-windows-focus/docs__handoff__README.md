# 完整范围清单：读取、状态和维护

先读根目录[NEXT_AI_START_HERE.md](../../NEXT_AI_START_HERE.md)。

> 最新[2026-11-13第七轮验证](../audits/2026-11-13-native-verification-7.md) → [八项剩余任务](../superpowers/plans/2026-11-13-validation-followup.md)。原scope/baseline/validation保留历史；**先应用[晚间覆盖层](scope-updates-2026-11-12-late.json)，再应用[第一轮覆盖层](scope-updates-2026-11-13.json)、[第二轮覆盖层](scope-updates-2026-11-13-2.json)、[第三轮覆盖层](scope-updates-2026-11-13-3.json)、[第四轮覆盖层](scope-updates-2026-11-13-4.json)、[第五轮覆盖层](scope-updates-2026-11-13-5.json)、[第六轮覆盖层](scope-updates-2026-11-13-6.json)、[第七轮覆盖层](scope-updates-2026-11-13-7.json)**。部分修复保留，不把内部测试或实施者自报当整项验收。

| 文件 | 用途 |
| --- | --- |
| [完整执行图](../superpowers/plans/2026-11-12-complete-replica-execution-map.md) | P00–P14、81个工作包，每项的前置/代码/动作/验证/退出条件 |
| [环境和证据手册](reference-and-environment.md) | 同机恢复、跨机材料、实际工具/原包/私人样本位置 |
| [模块索引](module-index.md) | 全部115类需求标签、引用数、建议工作包 |
| [scope-backlog.json](scope-backlog.json) | 当前全部81工作包、115标签、26世界、1809关、1743身份、147/55旧注册表候选、24界面流程、9项联网服务 |
| [baseline-2026-11-12.json](baseline-2026-11-12.json) | 当前HEAD/dirty/source摘要与最近一次实测结果，保留时间边界 |

最初交接文档批次只整理计划和清单，没有改变运行时代码。2026-11-13 第五轮之后的两批修复已把 OBB 套件从 58/60 拉到 70/70：schema2 合同测试恢复，太阳节奏来源、四态解析与 mechanism 门槛、冲突 base/max 不得驱动天空均已落地（Task 3 步骤 1-4）；native 26/26、desktop 33/33 复查通过。其输入/日志和源码摘要见本轮审核 JSON 与 records。不要继续把最初validation的旧指纹匹配结果当当前代码证明。

## 状态不能混淆

- `reference_status/behavior_status=not_accepted`表示尚无完整独立同版验收，不表示完全没有代码。
- 每关`initializable_per_row=null`表示本次文档快照没有重新逐行评估；已实测的全局1794只保留在aggregate，不据此猜每条状态。
- `actual_entry_binding`和`actual_release_classification`仍待P03核实；已发现身份全部列入，但不能把所有1743条都当玩家可选角色。
- 名字候选不等于绑定通过；建议工作包仅为组织工作，不是原版行为结论。属性类可由同一处理器消费。
- 更新记录时，推荐分别增加`evidence/implementation/internal_test/reference/release`状态及证据链接，保留原字段；未核实不可接入的NET项不填`verified_unavailable=true`。

## 按需读取，不把3MB清单全部交给模型

在仓库根目录、已载入Python开发环境的PowerShell中：

```powershell
@'
import json
from pathlib import Path
r = json.loads(Path('docs/handoff/scope-backlog.json').read_text(encoding='utf-8'))
for filename in ['scope-updates-2026-11-12-late.json', 'scope-updates-2026-11-13.json', 'scope-updates-2026-11-13-2.json', 'scope-updates-2026-11-13-3.json', 'scope-updates-2026-11-13-4.json', 'scope-updates-2026-11-13-5.json', 'scope-updates-2026-11-13-6.json', 'scope-updates-2026-11-13-7.json']:
    overlay = json.loads((Path('docs/handoff') / filename).read_text(encoding='utf-8'))
    for collection, updates in overlay['updates'].items():
        by_id = {row['id']: row for row in r[collection]}
        for update in updates:
            by_id[update['id']].update(update)
    r['current_level_aggregate'] = overlay['current_level_aggregate']
print(r['counts'])
print(next(x for x in r['work_packages'] if x['id'] == 'P10.3'))
print(next(x for x in r['module_backlog'] if x['tag'] == 'railcart'))
print(next(x for x in r['level_backlog'] if x['legacy_id'] == 'cowboy_12'))
print([x for x in r['actor_backlog'] if x['type_name'] == 'peashooter'])
'@ | python -
```

同名角色可能返回多项，按document/object身份处理；不能选择最后一项。按世界/建议工作包筛选，可逐批读取；每关的全部module标签及未解析边数已经记录。

旧快照source_fingerprints与当前源码不同是已记录的后续变化，不要为让它“匹配”覆盖历史。核对当前代码用新审核JSON的file_sha256；刷新输入时保留新旧组和变化原因。

## 更新来源

1. P任务：完整执行图的表格行；保留稳定ID，删除/合并任务要有原因和替代ID。
2. MOD/LVL：`content/native/level_requirements.json`及`content/levels/*.json`；来源图变更先完成独立解码/生成物核验，再更新标签和分母。
3. WORLD：`content/worlds.json`，旧顺序只是当前桌面数据，不自动证明原版地图顺序。
4. ACT/注册表：重新运行`tools/obb/actor_identities.py`，源全数据在本地`build/identity-catalog/identities.json`；公开清单只提取身份/源定位/解析状态，不复制objdata。
5. UI/NET：按P11/P12原版实际入口调查添加，每次注明日期/组合；新发现入口不能因为原清单没有就忽略。
6. 原包/资源/私人证据路径见环境手册；快照source_fingerprints用于发现陈旧清单，不替代实际引用语义/行为验证。

本机文档生成辅助脚本在`build/handoff/generate-scope.py`，是一次性快照工具，不随Git承诺交付。**条目已有执行进度后，不可直接重跑覆盖：它会重置初始状态。**后续刷新按稳定ID合并任务记录/证据，保存旧快照和变化原因；不同参考组合不能直接继承旧验收通过状态。跨机没有脚本也可按上述来源和JSON结构重建清单；所需身份与索引已经完整保存在公开清单，不依赖脚本才能阅读接手。

## 每次完成一个条目的最低记录

```json
{
  "task_id": "MOD/railcart",
  "work_package": "P06.4",
  "source_commit_or_working_tree_hash": "<实际值>",
  "reference_group": "<APK/OBB/core/save/input组合>",
  "evidence": ["<原版来源及本地/公开摘要链接>"],
  "implementation_files": ["<实际文件>"],
  "tests": [{"command": "<实际运行命令>", "result": "<实际结果>"}],
  "remaining_differences": ["<仍未通过的字段/动作/表现>"],
  "status": "implemented_or_reference_pass_etc"
}
```

示例中的占位符不是真实完成记录。不能通过复制示例或统一置状态批量关闭条目；验收定义以执行图为准。
