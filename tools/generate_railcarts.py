"""Generate every explicitly resolved rail module, preserving raw source objects."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/obb'))
sys.path.insert(0, str(ROOT / 'docs/evidence/obb'))
import rton_decode as decoder
from rail_layouts import layouts_from_requirements


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--blob', type=Path, default=ROOT / 'docs/evidence/obb/composite-shell.bin')
    parser.add_argument('--requirements', type=Path, default=ROOT / 'content/native/level_requirements.json')
    parser.add_argument('--out', type=Path, default=ROOT / 'content/native/railcarts.json')
    parser.add_argument('--report', type=Path, default=ROOT / 'docs/evidence/railcart-layouts.md')
    args = parser.parse_args()
    blob = args.blob.read_bytes()
    requirements = json.loads(args.requirements.read_text(encoding='utf-8'))
    blob_hash = hashlib.sha256(blob).hexdigest()
    decoder_hash = hashlib.sha256(Path(decoder.__file__).read_bytes()).hexdigest()
    for row in requirements:
        if row['source'].get('blob_sha256') != blob_hash or row['source'].get('decoder_sha256') != decoder_hash:
            raise ValueError(f"Stale requirement source: {row['id']}; regenerate scoped requirements first")
    documents = [decoder.to_compare(decoder.decode_document(raw)['doc']) for _, raw in decoder.find_documents(blob)]
    layouts = layouts_from_requirements(requirements, documents)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(layouts, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    blocked = [row for row in layouts if row['unsupported']]
    report = ['# 原版声明的轨道布局', '', f'声明关卡 {len(layouts)}；需要进一步实现的布局 {len(blocked)}。', '',
              '输入来自作用域需求表，不以旧 extra.minecarts 标记决定范围；原始对象、整数串转换和未支持项均保留。', '',
              '| 关卡 | 车 | 轨道段 | 未支持原因 |', '| --- | --- | --- | --- |']
    report += [f"| {row['id']} | {len(row['carts'])} | {len(row['rails'])} | {'; '.join(row['unsupported'])} |" for row in layouts]
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text('\n'.join(report) + '\n', encoding='utf-8')
    print(f'levels={len(layouts)} unsupported_layouts={len(blocked)} authored_empty={sum(not row["carts"] for row in layouts)}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
