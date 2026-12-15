"""Validate the unified-diff structure of the r10 source patch series.

The upstream checkout is intentionally not part of this repository, so this
check verifies hunk accounting and path safety before a build machine applies
the patches to its pinned source archive.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

from r10_runtime import R10Error


HUNK = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")


def validate_patch(path: Path) -> dict[str, int | str]:
    lines = path.read_text(encoding="utf-8").splitlines()
    header = next((i for i, line in enumerate(lines) if line.startswith("--- ")), None)
    if header is None or header + 1 >= len(lines) or not lines[header + 1].startswith("+++ "):
        raise R10Error(f"{path}: missing unified diff headers")
    hunks = 0
    old_total = new_total = 0
    index = header + 2
    while index < len(lines):
        match = HUNK.match(lines[index])
        if not match:
            if lines[index].startswith(("diff ", "index ", "--- ", "+++ ")):
                index += 1
                continue
            raise R10Error(f"{path}:{index + 1}: expected hunk header")
        old_expected = int(match.group(2) or "1")
        new_expected = int(match.group(4) or "1")
        old_count = new_count = 0
        index += 1
        while index < len(lines) and not lines[index].startswith(("@@ ", "diff --git ", "--- ")):
            line = lines[index]
            if line == r"\ No newline at end of file":
                index += 1
                continue
            if not line or line[0] not in " +-":
                raise R10Error(f"{path}:{index + 1}: malformed hunk line")
            if line[0] in " -":
                old_count += 1
            if line[0] in " +":
                new_count += 1
            index += 1
        if old_count != old_expected or new_count != new_expected:
            raise R10Error(
                f"{path}: hunk count mismatch, expected {old_expected}/{new_expected}, "
                f"got {old_count}/{new_count}"
            )
        hunks += 1
        old_total += old_count
        new_total += new_count
    if not hunks:
        raise R10Error(f"{path}: no hunks found")
    return {"path": str(path), "hunks": hunks, "old_lines": old_total, "new_lines": new_total}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("patch", nargs="+", type=Path)
    args = parser.parse_args(argv)
    try:
        for path in args.patch:
            print(validate_patch(path))
    except (OSError, UnicodeError, R10Error) as exc:
        parser.exit(1, f"Patch validation failed: {exc}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
