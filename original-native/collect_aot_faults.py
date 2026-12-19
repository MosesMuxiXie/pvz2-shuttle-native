"""Turn local cache-only failures into a deduplicated, address-only regression list."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
from zipfile import ZipFile

from aot_indirect_targets import Image, MODULES
from inputs import APK, check_file

BASE = re.compile(r"\bAOT image ([a-zA-Z0-9_+.]+) base=(0x[0-9A-Fa-f]{1,16})\b")
MISSING = re.compile(r"\bAOT-003: unit pc=(0x[0-9A-Fa-f]{1,16})\b")


def collect(streams, ranges):
    """Never guess a base across restarts or emit an absolute PC, URL or path."""
    seen = Counter()
    unknown = 0
    for lines in streams:
        bases = {}
        for line in lines:
            if "session started" in line:
                bases.clear()
            if match := BASE.search(line):
                if match[1] in ranges:
                    bases[match[1]] = int(match[2], 16)
            if match := MISSING.search(line):
                pc = int(match[1], 16)
                candidates = [(name, pc - base) for name, base in bases.items()
                              if ranges[name][0] <= pc - base < ranges[name][1] and not (pc - base) % 4]
                if len(candidates) == 1:
                    seen[candidates[0]] += 1
                else:
                    unknown += 1
    return {"apk_sha256": APK[2], "unmapped": unknown,
            "faults": [{"module": name, "offset": hex(offset), "hits": count}
                       for (name, offset), count in sorted(seen.items())]}


def inspect(apk, paths):
    check_file(apk, *APK[1:])
    ranges = {}
    with ZipFile(apk) as archive:
        for name in MODULES:
            image = Image(archive.read("lib/arm64-v8a/" + name))
            ranges[name] = (image.start, image.end)

    def lines(path):
        with path.open(encoding="utf8", errors="replace") as log:
            yield from log
    return collect(map(lines, paths), ranges)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--apk", type=Path, required=True)
    cli.add_argument("logs", type=Path, nargs="+")
    args = cli.parse_args()
    report = inspect(args.apk, args.logs)
    print(json.dumps(report, indent=2))
    raise SystemExit(1 if report["unmapped"] or report["faults"] else 0)
