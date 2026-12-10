"""Join desktop level ids to their archive entry and release evidence.

P03.3 asks for a single table that turns "the level the player picks" into "the
package key, document slot and source digest it came from", with the synthetic
records called out instead of being silently mixed in. This script only joins
existing evidence: it never re-derives a level and never marks a record as
原版 because of its title.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path


def load(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def build(levels_dir: Path, requirements: Path, archive: str):
    levels = [load(path) for path in sorted(levels_dir.glob("*.json"))]
    requirements_by_id = {row["id"]: row for row in load(requirements)}
    entries = []
    for level in levels:
        extra = level.get("extra") or {}
        requirement = requirements_by_id.get(level["id"])
        if requirement is None:
            raise ValueError(f"level '{level['id']}' has no archive requirement")
        if requirement.get("package") != extra.get("package"):
            raise ValueError(f"level '{level['id']}' package differs between level and requirement")
        source = requirement["source"]
        entries.append({
            "id": level["id"],
            "world": level["world"],
            "index": level["index"],
            "title": level.get("title", ""),
            "name_key": extra.get("name_key"),
            "stage": extra.get("stage"),
            "level_number": extra.get("level_number"),
            "release": extra.get("source"),
            "synthetic": extra.get("source") != "obb",
            "package": requirement["package"],
            "document": requirement["document"],
            "archive": archive,
            "archive_path": (source.get("file") or {}).get("path"),
            "offset": source["offset"],
            "slot_length": source["length"],
            "slot_sha256": source["sha256"],
            "hash_scope": source["hash_scope"],
            "payload_length": source["payload_length"],
            "payload_sha256": source["payload_sha256"],
            "declared_modules": requirement.get("declared", []),
            "unresolved": requirement.get("unresolved", []),
        })
    if len(entries) != len(requirements_by_id):
        raise ValueError("requirements contain levels that no desktop level uses")
    return entries


def summarize(entries):
    releases = Counter(row["release"] for row in entries)
    synthetic_by_world = Counter(row["world"] for row in entries if row["synthetic"])
    without_slot = [row["id"] for row in entries if row["hash_scope"] != "aligned-slot"]
    without_modules = [row["id"] for row in entries if not row["declared_modules"]]
    house = [row for row in entries if "Your House" in (row["title"] or "")]
    return {
        "levels": len(entries),
        "releases": dict(releases),
        "synthetic": sum(1 for row in entries if row["synthetic"]),
        "synthetic_by_world": dict(synthetic_by_world.most_common()),
        "without_aligned_slot": len(without_slot),
        "without_declared_modules": len(without_modules),
        "house_entries": len(house),
        "documents": len({row["document"] for row in entries}),
        "archive_paths": len({row["archive_path"] for row in entries}),
    }


def markdown(entries, summary):
    lines = ["# Level entrypoints", "",
             f"- desktop levels: {summary['levels']}",
             f"- release split: " + ", ".join(f"{key} {value}" for key, value in summary["releases"].items()),
             f"- synthetic records: {summary['synthetic']}",
             f"- distinct documents: {summary['documents']}",
             f"- distinct archive paths: {summary['archive_paths']}",
             f"- entries without an aligned slot digest: {summary['without_aligned_slot']}",
             f"- entries without declared modules: {summary['without_declared_modules']}",
             "", "## Synthetic records by world", "", "| world | levels |", "| --- | --- |"]
    for world, count in summary["synthetic_by_world"].items():
        lines.append(f"| {world} | {count} |")

    lines += ["", "## Synthetic records (why they are not 原版)", "",
              "| id | title | name_key | declared modules |", "| --- | --- | --- | --- |"]
    for row in entries:
        if not row["synthetic"]:
            continue
        modules = ", ".join(sorted({item.get("tag", "") for item in row["declared_modules"]})) or "-"
        lines.append(f"| `{row['id']}` | {row['title']} | `{row['name_key'] or '-'}` | {modules} |")

    house = [row for row in entries if "Your House" in (row["title"] or "")]
    lines += ["", "## \"Your House\" entries", "",
              "| id | title | release | package | archive path |", "| --- | --- | --- | --- | --- |"]
    for row in house:
        lines.append(f"| `{row['id']}` | {row['title']} | {row['release']} | {row['package']} | "
                     f"`{row['archive_path']}` |")
    lines += ["", "A title such as \"Chapter 5 - Day N\" is a display label. Binding a scene to an "
                  "entrypoint still needs the level's own package key and, where a mode overrides the "
                  "board, its module evidence; this table supplies the former and never guesses the latter."]
    return "\n".join(lines) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--levels", type=Path, default=Path("content/levels"))
    parser.add_argument("--requirements", type=Path, default=Path("content/native/level_requirements.json"))
    parser.add_argument("--archive", default="main.460.com.ea.game.pvz2_shu.obb")
    parser.add_argument("--out", type=Path, default=Path("content/native/entrypoints.json"))
    parser.add_argument("--evidence", type=Path, default=Path("docs/evidence/entrypoints.md"))
    args = parser.parse_args(argv)

    entries = build(args.levels, args.requirements, args.archive)
    summary = summarize(entries)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps({"schema": 1, "archive": args.archive,
                                    "summary": summary, "levels": entries}, indent=1), encoding="utf-8")
    args.evidence.write_text(markdown(entries, summary), encoding="utf-8")
    print(json.dumps(summary))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
