"""Reassemble a signed Intel test bundle without extracting the producer's app."""
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tarfile

from aot_contract import REPORT, UNITS, canonical_json, validate_bundle


def restore(archive, directory, evidence):
    directory.mkdir(exist_ok=False)
    manifest = directory / "manifest.json"
    manifest.write_bytes(canonical_json(evidence["manifest"]))
    (directory / REPORT).write_bytes(canonical_json(evidence["report"]))
    prefix = None
    with tarfile.open(archive, mode="r:") as source:
        for member in source:
            match = re.fullmatch(
                r"(seed/translated/r10-460\.11-[^/]+)/([0-9a-f]{32}\.intel-macos\.objs|library-jit\.cache)",
                member.name)
            if not match:
                continue
            if not member.isfile() or prefix not in (None, match[1]) or not 0 < member.size < 2**30:
                raise ValueError("Invalid Intel cache entry")
            prefix = match[1]
            with source.extractfile(member) as src, (directory / match[2]).open("xb") as dst:
                shutil.copyfileobj(src, dst, 1024 * 1024)
    if not (directory / UNITS).is_file():
        raise ValueError("Intel unit cache missing")
    checked = validate_bundle(manifest, "macOS-x86_64")
    print("Verified Intel AOT before packaging:", checked["coverage"]["functions_aot"])


if __name__ == "__main__":
    restore(Path(sys.argv[1]), Path(sys.argv[2]), json.loads(os.environ["AOT_METADATA"]))
