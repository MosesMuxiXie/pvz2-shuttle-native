#!/usr/bin/env python3
"""Build content/native/bosses.json from the shipped Zomboss modules.

Every boss level names its resource package in ``extra.package`` (``pkg_NNNN``),
which is the index of the RTON document inside the OBB's PACKAGES_CompositeShell
group.  Each of those documents carries one ZombossBattleModuleProperties object
(mech type, spawn grid position, reserved columns) and one ZombieZombossMech*
GoonProps object whose ``Stages`` array holds the hit points, anim rate, idle
window and stun time of every boss phase, plus the action aliases used in that
phase.

The engine consumes a deliberately small projection of that data: the spawn
cell, the reserved columns, and per stage the hit points, anim rate, idle
window, and the drop-zombie actions (weight, column range, count range, zombie
names and weights, spawn delay and fall time).  Everything else in the shipped
records (projectiles, rush, fire, blower, art) is catalogued in
docs/evidence/rton-findings.md but not modelled yet.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
EVIDENCE = ROOT / "docs" / "evidence" / "obb"
sys.path.insert(0, str(EVIDENCE))

import rton_decode as R  # noqa: E402


def camel(name: str) -> str:
    return "".join(part.capitalize() for part in name.split("_"))


def load_documents(blob: pathlib.Path):
    buffer = blob.read_bytes()
    documents = []
    for _, raw in R.find_documents(buffer):
        try:
            documents.append(R.to_plain(R.decode_document(raw)["doc"]))
        except Exception:  # pragma: no cover - keeps a corrupt doc from aborting
            documents.append(None)
    return documents


def objects(document):
    if not document:
        return []
    return document.get("objects", [])


def as_int(value, fallback=0):
    try:
        return int(value)
    except (TypeError, ValueError):
        return fallback


def as_float(value, fallback=0.0):
    try:
        return float(value)
    except (TypeError, ValueError):
        return fallback


def zombie_names(action):
    names = action.get("ZombieNames")
    if isinstance(names, list):
        return [str(name) for name in names]
    if isinstance(names, str):
        return [names]
    return []


def weights(action, count):
    raw = action.get("ZombieWeights")
    if isinstance(raw, list) and raw:
        return [as_float(value, 1.0) for value in raw]
    if isinstance(raw, str):
        parts = [part for part in raw.replace(",", " ").split() if part]
        if parts:
            return [as_float(part, 1.0) for part in parts]
    return [1.0] * count


SUMMON_CLASSES = {
    "ZombieDropZombiesOnBoardActionDefinition",
    "ZombossSummonActionDefinition",
}


def summon_action(action):
    kind = action.get("objclass")
    data = action.get("objdata", {})
    if kind == "ZombossSummonActionDefinition":
        # This schema spawns a wave rather than fixed columns, and its counts are
        # wave points (SpawnZombieWavePointRange).  Convert points to zombies with
        # a documented approximation: one zombie per 150 points, at least one.
        points = data.get("SpawnZombieWavePointRange") or {}
        low = min(12, max(1, round(as_float(points.get("Min"), 400.0) / 400.0)))
        high = min(12, max(low, round(as_float(points.get("Max"), 1200.0) / 400.0)))
        names = data.get("SpawnZombieTypes")
        names = [str(name) for name in names] if isinstance(names, list) else []
        return {
            "kind": "wave",
            "weight": as_float(data.get("Weight"), 1.0),
            "column_start": 0,
            "column_end": 8,
            "min_count": low,
            "max_count": high,
            "zombies": names,
            "zombie_weights": [1.0] * len(names),
            "spawn_delay": as_float(data.get("SpawnStartTime"), 0.0),
            "fall_time": 0.0,
        }
    return {
        "kind": "drop",
        "weight": as_float(data.get("Weight"), 1.0),
        "column_start": as_int(data.get("ColumnStart"), 0),
        "column_end": as_int(data.get("ColumnEnd"), 8),
        "min_count": as_int(data.get("MinSpawn"), 1),
        "max_count": as_int(data.get("MaxSpawn"), 1),
        "zombies": zombie_names(data),
        "zombie_weights": weights(data, len(zombie_names(data))),
        "spawn_delay": as_float(data.get("TimeBeforeSpawn"), 0.0),
        "fall_time": as_float(data.get("ZombieFallTime"), 0.0),
    }


def stage_record(stage, actions_by_alias):
    summons = []
    for entry in stage.get("Actions") or []:
        if not isinstance(entry, list) or len(entry) != 2:
            continue
        action = actions_by_alias.get(entry[1])
        if not action:
            continue
        if action.get("objclass") not in SUMMON_CLASSES:
            continue
        record = summon_action(action)
        if record["zombies"]:
            summons.append(record)
    idle = stage.get("IdleTime") or {}
    return {
        "hit_points": as_float(stage.get("HitPoints"), 0.0),
        "anim_rate": as_float(stage.get("AnimRateModifier"), 1.0),
        "stun_time": as_float(stage.get("StunTime"), 0.0),
        "idle_min": as_float(idle.get("Min"), 1.0),
        "idle_max": as_float(idle.get("Max"), 1.0),
        "summons": summons,
    }


def build_indexes(documents):
    """Alias -> object-data for mech props and drop-zombie actions.

    The mech props and the summon actions are not stored in the level's own
    document: they live in the shared Zombies/Actions tables (for example
    doc2112 holds every ZombieZombossMech*Props record).  One pass over the
    archive builds both lookups.
    """
    mechs = {}
    actions = {}
    for document in documents:
        for entry in objects(document):
            alias = entry.get("aliases") or []
            if not alias:
                continue
            name = alias[0]
            klass = entry.get("objclass", "")
            if klass.startswith("ZombieZombossMech") and klass.endswith("Props"):
                mechs.setdefault(name.lower(), entry.get("objdata", {}))
            elif klass in SUMMON_CLASSES:
                actions.setdefault(name, {"objclass": klass, "objdata": entry.get("objdata", {})})
    return mechs, actions


def build_level(level, documents, mechs, actions):
    extra = level.get("extra") or {}
    package = extra.get("package")
    if not isinstance(package, str) or not package.startswith("pkg_"):
        return None, "no package"
    try:
        index = int(package[4:])
    except ValueError:
        return None, "bad package"
    if index >= len(documents):
        return None, "package outside the archive"
    module = None
    for entry in objects(documents[index]):
        if entry.get("objclass") == "ZombossBattleModuleProperties":
            module = entry.get("objdata", {})
            break
    if module is None:
        return None, "no battle module"
    mech_name = module.get("ZombossMechType")
    if not isinstance(mech_name, str):
        return None, "no mech type"
    suffix = mech_name[len("zombossmech_"):] if mech_name.startswith("zombossmech_") else mech_name
    # Aliases spell worlds as one CamelCase word ("ChineseGarden"), so the
    # lookup is case-insensitive on the flattened mech name.
    candidates = ["zombiezombossmech" + suffix.replace("_", "")]
    if suffix.startswith("added_"):
        candidates.append("zombiezombossmech" + suffix[len("added_"):])
    candidates.append("zombiezombossmech" + suffix.replace("_", "").rstrip("0123456789"))
    props = None
    for candidate in candidates:
        props = mechs.get(candidate.lower())
        if props is not None:
            break
    actions_by_alias = actions
    if props is None:
        return None, f"no mech props for {mech_name}"
    stages = props.get("Stages") or []
    if not stages:
        return None, "no stages"
    spawn = module.get("ZombossSpawnGridPosition") or {}
    row = as_int(spawn.get("mY"), 3)
    column = spawn.get("mX")
    record = {
        "id": level.get("id"),
        "mech": module.get("ZombossMechType"),
        "spawn_row": row,
        "spawn_column": 8 if column is None else as_int(column, 8),
        "reserved_columns": as_int(module.get("ReservedColumnCount"), 0),
        "death_row": as_int(module.get("ZombossDeathRow"), row),
        "death_column": as_int(module.get("ZombossDeathColumn"), 0),
        "stages": [stage_record(stage, actions_by_alias) for stage in stages],
    }
    if not record["stages"] or record["stages"][0]["hit_points"] <= 0:
        return None, "stages carry no hit points"
    return record, None


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--blob", default=str(EVIDENCE / "composite-shell.bin"))
    parser.add_argument("--content", default=str(ROOT / "content"))
    parser.add_argument("--out", default=None)
    parser.add_argument("--report", default=None)
    args = parser.parse_args()

    levels_path = pathlib.Path(args.content) / "levels"
    levels = []
    for path in sorted(levels_path.glob("*.json")):
        with path.open(encoding="utf-8") as handle:
            level = json.load(handle)
        if (level.get("extra") or {}).get("boss"):
            levels.append(level)

    documents = load_documents(pathlib.Path(args.blob))
    mechs, actions = build_indexes(documents)
    records = []
    skipped = []
    for level in levels:
        record, reason = build_level(level, documents, mechs, actions)
        if record is None:
            skipped.append((level.get("id"), reason))
        else:
            records.append(record)

    out = pathlib.Path(args.out or (pathlib.Path(args.content) / "native" / "bosses.json"))
    out.write_text(json.dumps(records, indent=1, sort_keys=False) + "\n", encoding="utf-8")

    if args.report:
        lines = ["# Zomboss layouts", "", f"- levels: {len(records)}", f"- skipped: {len(skipped)}", ""]
        for skipped_id, reason in skipped:
            lines.append(f"- `{skipped_id}`: {reason}")
        pathlib.Path(args.report).write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"bosses={len(records)} skipped={len(skipped)} -> {out}")
    for skipped_id, reason in skipped:
        print(f"  skipped {skipped_id}: {reason}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
