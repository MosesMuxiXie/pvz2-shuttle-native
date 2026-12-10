"""Inventory shared/local actor identities without guessing behavioral equivalence."""
from __future__ import annotations
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import sys

from package_graph import PackageGraph
from level_index import read_packages
from level_requirements import local_obb

ROOT = Path(__file__).resolve().parents[2]
KINDS = {'PlantType': ('plants', 'packages/planttypes.rton'),
         'ZombieType': ('zombies', 'packages/zombietypes.rton')}


def inventory(documents, paths, registries, levels=()):
    graph = PackageGraph(documents, paths)
    observed = defaultdict(set)
    for level_id, document in levels:
        for target in graph.module_graph(document)['objects']:
            if target['objclass'] in KINDS:
                observed[(target['document'], target['index'])].add(level_id)
    actors = []
    shared_names = {kind: defaultdict(list) for kind in ('plants', 'zombies')}
    for document, doc in enumerate(documents):
        for index, obj in enumerate(doc.get('objects', [])):
            kind = obj.get('objclass')
            if kind not in KINDS:
                continue
            registry, shared_path = KINDS[kind]
            data = obj.get('objdata', {})
            scope = 'shared' if paths[document].replace('\\', '/').casefold() == shared_path else 'package'
            key = f'doc{document}/objects/{index}'
            aliases = obj.get('aliases', [])
            names = {name for name in [data.get('TypeName'), *aliases] if isinstance(name, str)}
            if scope == 'shared':
                for name in names:
                    shared_names[registry][name].append(key)
            seen = sorted(observed[(document, index)])
            properties = (graph.resolve(data['Properties'], document, f'/objects/{index}/objdata/Properties')
                          if 'Properties' in data else {'status': 'absent', 'targets': []})
            actors.append({'key': key, 'kind': kind, 'scope': scope,
                           'source': {'document': document, 'path': paths[document], 'pointer': f'/objects/{index}'},
                           'type_name': data.get('TypeName'), 'aliases': aliases,
                           'properties': properties, 'objdata': data, 'observed_from_levels': seen,
                           'reachability': 'observed_by_module_rtid' if seen else 'not_observed_by_module_rtid'})
    mappings = {}
    for registry, ids in registries.items():
        mappings[registry] = []
        for identifier in ids:
            candidates = sorted(shared_names[registry].get(identifier, []))
            status = 'unique_name_candidate' if len(candidates) == 1 else 'ambiguous_name' if candidates else 'unmapped'
            mappings[registry].append({'id': identifier, 'status': status, 'candidates': candidates,
                                      'behavior_verified': False})
    return {'actors': actors, 'registry': mappings,
            'limitations': ['Exact names are candidates, not behavioral equivalence.',
                            'Module RTID reachability excludes plain-string names and menu/shop routes.',
                            'Not observed is not proof of unreachable or hidden content.']}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--blob', type=Path, default=ROOT / 'docs/evidence/obb/composite-shell.bin')
    parser.add_argument('--obb', type=Path, default=local_obb())
    parser.add_argument('--content', type=Path, default=ROOT / 'content')
    parser.add_argument('--out', type=Path, default=ROOT / 'build/identity-catalog/identities.json')
    parser.add_argument('--report', type=Path, default=ROOT / 'docs/evidence/actor-identities.md')
    parser.add_argument('--summary', type=Path, default=ROOT / 'docs/evidence/actor-identities-summary.json')
    args = parser.parse_args()
    if args.obb is None:
        parser.error('--obb or configured local OBB required')
    sys.path.insert(0, str(ROOT / 'docs/evidence/obb'))
    import rton_decode as decoder
    blob = args.blob.read_bytes()
    entries, source = read_packages(args.obb)
    if hashlib.sha256(blob).hexdigest() != source['decompressed_stream_sha256']:
        raise ValueError('Blob does not match OBB PACKAGES')
    documents = [decoder.to_compare(decoder.decode_document(raw)['doc']) for _, raw in decoder.find_documents(blob)]
    if len(documents) != len(entries):
        raise ValueError('Document count differs from archive directory')
    registries = {name: [row['id'] for row in json.loads((args.content / f'{name}.json').read_text(encoding='utf-8'))]
                  for name in ('plants', 'zombies')}
    requirements = json.loads((args.content / 'native/level_requirements.json').read_text(encoding='utf-8'))
    if any(row['source'].get('blob_sha256') != source['decompressed_stream_sha256'] for row in requirements):
        raise ValueError('Requirements do not match source blob')
    result = inventory(documents, [entry.path for entry in entries], registries,
                       [(row['id'], row['document']) for row in requirements])
    result['source'] = {**source, 'decoder_sha256': hashlib.sha256(Path(decoder.__file__).read_bytes()).hexdigest()}
    counts = Counter(f"{row['scope']}:{row['kind']}" for row in result['actors'])
    summary = {'source': result['source'], 'actors': dict(counts),
               'observed_by_module_rtid': sum(bool(row['observed_from_levels']) for row in result['actors']),
               'registry': {name: dict(Counter(row['status'] for row in mappings)) for name, mappings in result['registry'].items()},
               'properties': dict(Counter(row['properties']['status'] for row in result['actors'])),
               'limitations': result['limitations']}
    for path, data in ((args.out, result), (args.summary, summary)):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(data, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    report = ['# 原版角色身份盘点', '', '共享表、关卡局部定义和旧客户端名字候选分开记录，不把记录数当作玩家角色数。', '',
              '## 原始身份', '', '| 类别 | 记录数 |', '| --- | --- |']
    report += [f'| {key} | {value} |' for key, value in sorted(counts.items())]
    report += ['', '## 旧注册表候选', '', '| 注册表 | 名称匹配状态 | 数量 |', '| --- | --- | --- |']
    for name, statuses in summary['registry'].items():
        report += [f'| {name} | {status} | {count} |' for status, count in statuses.items()]
    report += ['', '完整对象、属性引用状态和已观察到的关卡引用在本地 `build/identity-catalog/identities.json`。',
               '名称匹配不证明行为、参数或变体相同；RTID 可达扫描不含普通字符串名称和菜单/商城路由。',
               '未观察到的身份仍保持待确认，不能删除或标记为不可达。自定义 PlantLittleSunflower 等框架保留原始身份待逆向/动态校准。']
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text('\n'.join(report) + '\n', encoding='utf-8')
    print(json.dumps({key: summary[key] for key in ('actors', 'registry', 'observed_by_module_rtid')}, ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
