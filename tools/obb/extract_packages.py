"""Extract the selected reference's PACKAGES stream by directory name and pinned hashes.

Unlike the historical fixed-offset extractor, this follows the archive directory and
handles the compression selected by that subgroup. Both reference hashes are checked
before the active output is replaced.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import tempfile

from level_index import read_packages_stream

ROOT = Path(__file__).resolve().parents[2]


def file_digest(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(8 * 1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def same_path(left: Path, right: Path) -> bool:
    return left.resolve() == right.resolve() or (
        left.exists() and right.exists() and left.samefile(right))


def extract(obb: Path, output: Path, *, expected_obb_sha256: str,
            expected_stream_sha256: str) -> dict:
    if same_path(obb, output):
        raise ValueError('PACKAGES output must not replace the source OBB')
    if not expected_obb_sha256 or not expected_stream_sha256:
        raise ValueError('both reviewed reference hashes are required')
    obb_hash = file_digest(obb)
    if obb_hash != expected_obb_sha256:
        raise ValueError('OBB does not match the selected reference')
    entries, metadata, raw = read_packages_stream(obb)
    stream_hash = hashlib.sha256(raw).hexdigest()
    if stream_hash != expected_stream_sha256:
        raise ValueError('PACKAGES stream does not match the selected reference')
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=output.parent, prefix=output.name + '.',
                                         suffix='.tmp', delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(raw)
        os.replace(temporary, output)
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()
    return {**metadata, 'obb_sha256': obb_hash,
            'decompressed_stream_sha256': stream_hash,
            'decompressed_stream_bytes': len(raw), 'documents': len(entries)}


def main() -> int:
    config_path = Path(os.environ.get('PVZ_DEV_CONFIG', Path.home() / '.codex/tools/pvz-shuttle/environment.json'))
    config = json.loads(config_path.read_text(encoding='utf-8-sig')) if config_path.exists() else {}
    reference = config.get('Reference', {})
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--obb', type=Path, default=reference.get('Obb'))
    parser.add_argument('--out', type=Path, default=ROOT / 'docs/evidence/obb/composite-shell.bin')
    parser.add_argument('--expected-obb-sha256', default=reference.get('ObbSha256'))
    parser.add_argument('--expected-stream-sha256', default=reference.get('PackagesSha256'))
    parser.add_argument('--metadata', type=Path)
    args = parser.parse_args()
    if args.obb is None or not args.expected_obb_sha256 or not args.expected_stream_sha256:
        parser.error('configure the selected reference or provide --obb and both expected hashes')
    if args.metadata and (same_path(args.metadata, args.obb) or same_path(args.metadata, args.out)):
        parser.error('metadata must not replace the source OBB or PACKAGES output')
    try:
        report = extract(args.obb, args.out, expected_obb_sha256=args.expected_obb_sha256,
                         expected_stream_sha256=args.expected_stream_sha256)
    except (OSError, ValueError) as error:
        parser.exit(1, f'extract_packages: {error}\n')
    if args.metadata:
        args.metadata.parent.mkdir(parents=True, exist_ok=True)
        args.metadata.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
