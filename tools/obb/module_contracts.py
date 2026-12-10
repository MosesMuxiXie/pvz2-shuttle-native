"""Module capability contracts: what the native client actually runs per module tag.

A level may claim a module in its shipped package. Claiming it is not the same as
running it, so every tag gets a contract with the fields it consumes, the state it
activates and the handler that runs it. `mechanism` may only be true when every
declared tag has status `implemented`; tags the engine does not run stay visible
instead of disappearing into a short allow list.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# status meanings:
#   implemented  the engine runs the module and a test covers the behaviour
#   partial      some behaviour runs, at least one shipped field or branch is missing
#   data_only    the value is loaded and validated but nothing acts on it
#   unimplemented no runtime handler exists
# handler names point at the code that consumes the module.
CONTRACTS: dict[str, dict] = {
    'seed_bank': {
        'status': 'implemented',
        'handler': 'Battle::makeCard/plant',
        'fields': ['SeedPackets', 'StartingSun', 'SeedBankSlots'],
        'activation': 'always, during choosing and planting',
        'evidence': 'native/tests/first_battle_test.cpp, plantfood_test.cpp',
    },
    'sun_dropper': {
        'status': 'implemented',
        'handler': 'Battle::step (sky sun)',
        'fields': ['InitialSunDropDelay', 'SunCountdownBase', 'SunCountdownRange',
                   'SunCountdownIncreasePerSun', 'SunCountdownMax'],
        'activation': 'declared dropper module; night levels keep the sky disabled',
        'evidence': 'native/tests/first_battle_test.cpp, behavior_test.cpp (runNight)',
    },
    'lawn_mower': {
        'status': 'implemented',
        'handler': 'Battle::updateMowers',
        'fields': [],
        'activation': 'a zombie reaches column zero with a ready mower',
        'evidence': 'native/tests/first_battle_test.cpp',
    },
    'zombies_ate_your_brains': {
        'status': 'implemented',
        'handler': 'Battle::updateZombies/finish',
        'fields': [],
        'activation': 'loss condition',
        'evidence': 'native/tests/first_battle_test.cpp (lost scenario)',
    },
    'zombies_dead_win_con': {
        'status': 'implemented',
        'handler': 'Battle::step (objective gate)',
        'fields': [],
        'activation': 'win condition, now gated by boss and hidden vases',
        'evidence': 'native/tests/mode_objective_test.cpp',
    },
    'wave_manager': {
        'status': 'data_only',
        'handler': None,
        'fields': ['Waves', 'WaveCount', 'FlagWaveInterval', 'WaveSpendingPoints',
                   'WaveSpendingPointIncrement'],
        'activation': 'always while playing',
        'evidence': 'content/native/waves.json (tools/obb/wave_layouts.py), docs/evidence/wave-plans.md',
        'missing': 'the runtime still spawns synthetic waves: 1,713 authored plans are extracted '
                   'but 8,140 non-spawn wave actions and 135 unresolved action references are not '
                   'implemented, and only 19 of 781 zombie type aliases exist in the engine registry',
    },
    'standard_level_intro': {
        'status': 'unimplemented',
        'handler': None,
        'fields': [],
        'activation': 'level start',
        'evidence': 'no intro sequence is drawn',
    },
    'zomboss_battle': {
        'status': 'partial',
        'handler': 'Battle::updateBoss/summonBossZombies',
        'fields': ['ZombossMechType', 'ZombossSpawnGridPosition', 'ReservedColumnCount',
                   'Stages', 'Actions'],
        'activation': 'boss levels',
        'evidence': 'native/tests/targeting_test.cpp, mode_objective_test.cpp',
        'missing': 'non-summon stage actions are dropped, wave-type summons still approximate '
                   'spawn counts, and fall_time is logged but does not delay the zombie',
    },
    'zomboss_battle_intro': {
        'status': 'unimplemented',
        'handler': None,
        'fields': [],
        'activation': 'before a boss fight',
        'evidence': 'no intro animation is drawn',
    },
    'railcart': {
        'status': 'partial',
        'handler': 'Battle::updateMinecarts',
        'fields': ['Railcarts', 'Rails', 'RailcarType'],
        'activation': 'rail levels',
        'evidence': 'native/tests/behavior_test.cpp (runMinecart/runRailLayout)',
        'missing': 'a plant cannot board a cart and the player cannot drive it; five levels '
                   'still have carts outside every authored segment',
    },
    'vase_breaker_preset': {
        'status': 'partial',
        'handler': 'Battle::breakVase',
        'fields': ['Vases', 'MinColumnIndex', 'MaxColumnIndex', 'GridSquareExcludelist'],
        'activation': 'vasebreaker levels with a layout overlay',
        'evidence': 'native/tests/behavior_test.cpp (runVasebreaker/runVaseCollect)',
        'missing': 'collectables are limited to plant food and sun; four presets hold more '
                   'contents than grid cells and stay blocked',
    },
    'vase_breaker_arcade': {
        'status': 'partial',
        'handler': 'Battle (vasebreaker mode)',
        'fields': ['LevelPack', 'EndlessLevel'],
        'activation': 'arcade vasebreaker',
        'evidence': 'native/tests/mode_objective_test.cpp',
        'missing': 'no arcade progression, endless levels or reward power-ups',
    },
    'conveyor_seed_bank': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['ConveyorPackets'],
        'activation': 'conveyor levels (346)',
        'evidence': 'no conveyor is simulated',
    },
    'star_challenge': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['Challenges'],
        'activation': 'star challenge levels with optional goals',
        'evidence': 'goals are not evaluated',
    },
    'protect_the_plant': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['PlantType'],
        'activation': 'levels that lose when a specific plant dies',
        'evidence': 'no protect objective exists',
    },
    'initial_plant': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['Plants'],
        'activation': 'pre-placed plants',
        'evidence': 'the board starts empty',
    },
    'initial_zombie': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['Zombies'],
        'activation': 'pre-placed zombies',
        'evidence': 'the board starts empty',
    },
    'initial_grid_item': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['GridItems'],
        'activation': 'pre-placed grid items',
        'evidence': 'no grid items are modelled',
    },
    'gravestone': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['GridItems'],
        'activation': 'graveyard levels',
        'evidence': 'no gravestones are drawn or raised',
    },
    'level_escalation': {
        'status': 'unimplemented',
        'handler': None,
        'fields': ['Escalation'],
        'activation': 'escalating difficulty',
        'evidence': 'difficulty does not scale',
    },
    'level_difficulty_scaling': {
        'status': 'unimplemented',
        'handler': None,
        'fields': [],
        'activation': 'difficulty scaling',
        'evidence': 'difficulty does not scale',
    },
}

DEFAULT = {'status': 'unimplemented', 'handler': None, 'fields': [], 'activation': 'unknown',
           'evidence': 'no contract yet'}


def contracts_for(tags: list[str]) -> dict[str, dict]:
    return {tag: CONTRACTS.get(tag, dict(DEFAULT)) for tag in sorted(tags)}


def summarize(records: list[dict]) -> dict:
    """Count levels by the worst module status they declare."""
    order = ['implemented', 'partial', 'data_only', 'unimplemented']
    ranks = {name: index for index, name in enumerate(order)}
    states = {name: 0 for name in order}
    states['no_modules'] = 0
    for record in records:
        tags = record['modules']
        if not tags:
            states['no_modules'] += 1
            continue
        worst = max(ranks[record['contracts'][tag]['status']] for tag in tags)
        states[order[worst]] += 1
    return states


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--requirements', type=Path, default=ROOT / 'content/native/level_requirements.json')
    parser.add_argument('--out', type=Path, default=ROOT / 'content/native/capabilities.json')
    parser.add_argument('--report', type=Path, default=ROOT / 'docs/evidence/module-contracts.md')
    args = parser.parse_args()
    requirements = json.loads(args.requirements.read_text(encoding='utf-8'))
    tags = sorted({tag for row in requirements for tag in row['modules']})
    contracts = contracts_for(tags)
    records = [{'id': row['id'], 'modules': row['modules'],
                'contracts': {tag: contracts[tag] for tag in row['modules']}} for row in requirements]
    states = summarize(records)
    payload = {
        'schema': 1,
        'source': {'requirements': str(args.requirements.relative_to(ROOT)).replace('\\', '/')},
        'statuses': ['implemented', 'partial', 'data_only', 'unimplemented'],
        'contracts': contracts,
        'summary': {'levels': len(levels := requirements), 'tags': len(tags),
                    'by_status': {name: sum(1 for c in contracts.values() if c['status'] == name)
                                  for name in ('implemented', 'partial', 'data_only', 'unimplemented')},
                    'levels_by_worst_module': states},
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(payload, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')

    lines = ['# 模块能力合同（115 类 MOD）', '',
             f"来源：`{payload['source']['requirements']}`；关卡 {payload['summary']['levels']}，标签 {len(tags)}。", '',
             '状态含义：`implemented` 有运行时处理器且有用例；`partial` 有处理器但至少缺一个出货字段或分支；'
             '`data_only` 只加载不生效；`unimplemented` 无处理器。`mechanism` 只有在关卡声明的每个标签都是 '
             '`implemented` 时才可能为真。', '',
             '| 标签 | 关卡数 | 状态 | 处理器 | 消费字段 | 缺失 |', '| --- | --- | --- | --- | --- | --- |']
    counts = {tag: sum(1 for row in requirements if tag in row['modules']) for tag in tags}
    for tag in sorted(tags, key=lambda name: (-counts[name], name)):
        contract = contracts[tag]
        lines.append(f"| `{tag}` | {counts[tag]} | {contract['status']} | "
                     f"{contract['handler'] or '—'} | {', '.join(contract['fields']) or '—'} | "
                     f"{contract.get('missing', '—')} |")
    lines += ['', '## 按最差模块聚合的关卡数', '',
              '| 状态 | 关卡 |', '| --- | --- |']
    lines += [f'| {name} | {value} |' for name, value in states.items()]
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print(f"tags={len(tags)} implemented={payload['summary']['by_status']['implemented']} "
          f"partial={payload['summary']['by_status']['partial']} "
          f"unimplemented={payload['summary']['by_status']['unimplemented']} "
          f"levels_without_modules={states['no_modules']}")
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
