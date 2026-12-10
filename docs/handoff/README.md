# 完整范围清单：读取、状态和维护

先读根目录[NEXT_AI_START_HERE.md](../../NEXT_AI_START_HERE.md)。

以[第十六轮验证](../audits/2026-11-17-windows-verification-16.md)和[当前八项计划](../superpowers/plans/2026-11-17-windows-validation-followup-16.md)为当前事实；旧轮次保留历史。依次应用全部18覆盖层和platform_scope；81稳定ID、80项当前Windows适用。

| 文件 | 用途 |
| --- | --- |
| [完整执行图](../superpowers/plans/2026-11-12-complete-replica-execution-map.md) | P00–P14共81工作包，前置、代码、动作、验证和退出条件 |
| [环境和证据手册](reference-and-environment.md) | 同机恢复、跨机材料、工具和原包/私人证据位置 |
| [模块索引](module-index.md) | 全部115类需求标签、引用数和建议工作包 |
| [scope-backlog.json](scope-backlog.json) | 原始范围快照：81工作包、115标签、26世界、1809关、1743身份、147/55旧注册表候选、24界面流程、9类联网 |
| [baseline-2026-11-12.json](baseline-2026-11-12.json) | 历史HEAD、dirty/source摘要及对应日期实测，不代替新审核 |
| [完整未完矩阵](windows-remaining-2026-11-16.md) | 当前Windows全部剩余范围和阶段退出条件 |

本轮10项既有输入变化和6份新材料，145主指纹/123采集指纹；新跑OBB158/dev49、核心定向8/桌面定向3、RTON6/6；仅重编译启动测试，30/39及包编译保留第十五轮。旧包新帧通过，参考5556当前离线。

第18轮§1–§5已推进到实机门槛：核心33/33、桌面43/43，原创关卡`original_yard_1`（3波4僵尸/400阳光）走`Catalog::originalLevels`与桌面入口，`original_settlement`打赢并结算到`frontyard:900`且重复/只读不改文件；同一staging出便携ZIP`ed3c0d5a…`（2663项，内含EXE`7a513591…`=构建输出）与Setup`aa1e1470…`（6,293,188字节），原生版改用独立AppId按用户装localappdata、与Python版共存；验收记录`docs/audits/2026-11-18-release-acceptance.json`。剩余三项都需要本机之外的资源：另一台机器的干净检出、真人窗口会话（缩放误触/焦点跳时/暂停无动作）、Win10/Win11干净机安装验收。

本轮覆盖：[第十六轮层](scope-updates-2026-11-17-windows-16.json)，详细剩余和样板次序见[完整矩阵](windows-remaining-2026-11-16.md)。

## 按需读取

在仓库根目录、已载入Python开发环境的PowerShell中：

```powershell
@'
import json
from pathlib import Path
r = json.loads(Path('docs/handoff/scope-backlog.json').read_text(encoding='utf-8'))
for filename in ['scope-updates-2026-11-12-late.json', 'scope-updates-2026-11-13.json', 'scope-updates-2026-11-13-2.json', 'scope-updates-2026-11-13-3.json', 'scope-updates-2026-11-13-4.json', 'scope-updates-2026-11-13-5.json', 'scope-updates-2026-11-13-6.json', 'scope-updates-2026-11-13-7.json', 'scope-updates-2026-11-15-windows.json', 'scope-updates-2026-11-16-windows.json', 'scope-updates-2026-11-16-windows-10.json', 'scope-updates-2026-11-16-windows-11.json', 'scope-updates-2026-11-16-data4609.json', 'scope-updates-2026-11-17-windows-12.json', 'scope-updates-2026-11-17-windows-13.json', 'scope-updates-2026-11-17-windows-14.json', 'scope-updates-2026-11-17-windows-15.json', 'scope-updates-2026-11-17-windows-16.json']:
    overlay = json.loads((Path('docs/handoff') / filename).read_text(encoding='utf-8'))
    for collection, updates in overlay['updates'].items():
        by_id = {row['id']: row for row in r[collection]}
        for update in updates:
            by_id[update['id']].update(update)
    r['current_level_aggregate'] = overlay['current_level_aggregate']
    if 'platform_scope' in overlay:
        r['platform_scope'] = overlay['platform_scope']
print(r['counts'])
print(next(x for x in r['work_packages'] if x['id'] == 'P10.3'))
print(next(x for x in r['module_backlog'] if x['tag'] == 'railcart'))
print(next(x for x in r['level_backlog'] if x['legacy_id'] == 'cowboy_12'))
print([x for x in r['actor_backlog'] if x['type_name'] == 'peashooter'])
'@ | python -
```

同名角色可能返回多项，按document/object身份处理，不选择最后一项。可按世界或建议工作包分批读取；每关的module标签和未解析边数均已记录。旧source_fingerprints与新源码不同是后续变化，不要为匹配而覆盖历史；核当前源码使用最新审核JSON的file_sha256。刷新参考输入时保留新旧组合和变化原因。

## 更新来源

1. P任务取自完整执行图表格行，保留稳定ID；删除或合并须说明原因和替代ID。
2. MOD/LVL取自`content/native/level_requirements.json`及`content/levels/*.json`；来源图变化先独立解码并验证生成物，再更新标签和分母。
3. WORLD取自`content/worlds.json`；桌面数据顺序不能自动证明原版地图顺序。
4. ACT/注册表通过`tools/obb/actor_identities.py`重新提取。本地完整数据在`build/identity-catalog/identities.json`；公开清单仅提取身份、源定位和解析状态，不复制objdata。
5. UI/NET按P11/P12调查原版实际入口，注明日期和参考组合；新入口必须补录。
6. 原包、资源和私人证据位置见环境手册。快照source_fingerprints用于发现陈旧清单，不替代引用语义或行为验证。

本机一次性快照脚本`build/handoff/generate-scope.py`不承诺随Git交付。**已有执行进度后不能直接重跑覆盖初始状态。** 后续按稳定ID合并任务记录/证据并保留旧快照；不同参考组合不能直接继承验收通过状态。跨机可按上述来源和公开JSON结构重建，读取交接不依赖该脚本。

## 每个条目的最低完成记录

```json
{
  "task_id": "MOD/railcart",
  "work_package": "P06.4",
  "source_commit_or_working_tree_hash": "<实际值>",
  "reference_group": "<APK/OBB/core/save/input组合>",
  "evidence": ["<原版来源与本地或公开摘要链接>"],
  "implementation_files": ["<实际文件>"],
  "tests": [{"command": "<实际命令>", "result": "<实际结果>"}],
  "remaining_differences": ["<未通过的字段/动作/表现>"],
  "status": "implemented_or_reference_pass_etc"
}
```

占位示例不是完成记录，不能复制示例或统一置状态来批量关闭条目。验收定义以执行图为准。
