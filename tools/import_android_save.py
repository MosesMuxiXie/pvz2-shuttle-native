#!/usr/bin/env python3
"""Audit an Android SHUTTLE PlayerInfo v9 save and optionally create playable PC progress."""

import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import struct
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
MAX_SAVE = 16 * 1024 * 1024
MAX_COUNTER = 2**31 - 1
MAX_PACKETS = 1_000_000  # Matches the PC progress reader.


def _integer(value, field, minimum=0, maximum=MAX_COUNTER):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ValueError(f"{field} must be an integer from {minimum} through {maximum}")
    return value


def _items(value, field):
    if not isinstance(value, list):
        raise ValueError(f"{field} must be a list")
    return value


def _object(value, field):
    if not isinstance(value, dict):
        raise ValueError(f"{field} must be an object")
    return value


def _unique_object(items):
    value = dict(items)
    if len(value) != len(items):
        raise ValueError("duplicate key in decoded RTON")
    return value


def _read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def read_android_save(source, decoder_dir):
    with source.open("rb") as stream:
        data = stream.read(MAX_SAVE + 1)
    if len(data) > MAX_SAVE:
        raise ValueError("Android save exceeds 16 MiB")
    if not data.startswith(b"RTON\x01\x00\x00\x00") or not data.endswith(b"DONE"):
        raise ValueError("expected a complete plain Android RTON v1 save")

    decoder_path = decoder_dir / "pyvz2rton.py"
    if not decoder_path.is_file():
        raise ValueError("RTON decoder missing: point --decoder-dir at pyvz2/OBBEdit/libraries")
    spec = importlib.util.spec_from_file_location("pyvz2rton", decoder_path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    stream = io.BytesIO(data[4:])
    stream.name = source.name
    warnings = []
    decoder = module.RTONDecoder(repairFiles=False, warning_message=warnings.append)
    try:
        root = _object(
            json.loads(decoder.parse_root_object(stream), object_pairs_hook=_unique_object),
            "RTON root",
        )
    except (EOFError, OverflowError, RecursionError, struct.error, TypeError, UnicodeError) as error:
        raise ValueError(f"cannot decode Android RTON ({type(error).__name__})") from error
    if warnings or stream.read() != b"DONE":
        raise ValueError("invalid RTON object terminator")
    if type(root.get("version")) is not int or root["version"] != 1:
        raise ValueError("unsupported Android save document version")
    profiles = [row for row in _items(root.get("objects"), "objects")
                if isinstance(row, dict) and row.get("objclass") == "PlayerInfo"]
    if len(profiles) != 1:
        raise ValueError("expected exactly one Android PlayerInfo object")
    profile = _object(profiles[0].get("objdata"), "PlayerInfo.objdata")
    return profile, {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def read_plant_mapping(path, roster_path):
    roster = {row["id"] for row in _items(_read_json(roster_path), "catalog plants")}
    rows = defaultdict(set)
    with path.open(encoding="utf-8-sig", newline="") as stream:
        sheet = csv.DictReader(stream)
        required = {"side", "client_id", "pack_type", "integer_id", "match_kind"}
        if not required.issubset(sheet.fieldnames or []):
            raise ValueError("invalid generated integer plant mapping")
        for row in sheet:
            if row["side"] != "plant" or not row["integer_id"]:
                continue
            plant = row["pack_type"]
            candidate = plant
            if row["match_kind"] in {"exact", "manual"} and row["client_id"] in roster:
                candidate = row["client_id"]
            if plant:
                rows[int(row["integer_id"])].add((plant, candidate if candidate in roster else ""))
    if not rows:
        raise ValueError("generated mapping contains no Android plant IDs")
    return rows


def _resolved_plant(mapping, android_id):
    rows = sorted(mapping.get(android_id, ()))
    details = {"androidId": android_id, "sourceTypes": sorted({name for name, _ in rows})}
    if len(rows) != 1:
        status = "ambiguous_android_id" if rows else "unknown_android_id"
    elif not rows[0][1]:
        status = "no_client_plant"
    else:
        return dict(details, clientId=rows[0][1], status="mapped")
    return dict(details, status=status)


def read_map_crosswalk(path, content):
    """Validate each proposed destination against its original package in the current catalog."""
    level_files = {path.stem: path for path in (content / "levels").glob("*.json")}
    mapped = {}
    for row in _items(_object(_read_json(path), "map crosswalk").get("rows"), "map crosswalk rows"):
        row = _object(row, "map crosswalk row")
        key = (_integer(row.get("worldId"), "worldId"), _integer(row.get("eventId"), "eventId"))
        if key in mapped:
            raise ValueError(f"duplicate map crosswalk key {key}")
        candidates = sorted(set(_items(row.get("nativeLevelIds", []), "nativeLevelIds")))
        source_package = row.get("sourcePackage")
        accepted = []
        for candidate in candidates:
            if not isinstance(candidate, str):
                raise ValueError("map crosswalk destination must be a level ID")
            if candidate in level_files and isinstance(source_package, str) and source_package:
                level = _read_json(level_files[candidate])
                if level.get("id") == candidate and level.get("extra", {}).get("package") == source_package:
                    accepted.append(candidate)
        mapped[key] = {
            "world": row.get("world"),
            "androidLevel": row.get("level"),
            "sourcePackage": source_package,
            "eventKindAmbiguous": row.get("eventKindAmbiguous", False) is True,
            "nativeLevelIds": accepted,
        }
    return mapped


def _map_audit(profile, crosswalk):
    rows = []
    for world in _items(profile.get("wmed", []), "wmed"):
        world_id = _integer(_object(world, "wmed row").get("w"), "wmed.w")
        for event in _items(world.get("e"), "wmed.e"):
            event = _object(event, "wmed.e row")
            event_id = _integer(event.get("i"), "wmed.e.i")
            row = dict(crosswalk.get((world_id, event_id), {}), worldId=world_id, eventId=event_id)
            row["sourceFields"] = sorted(event)
            candidates = row.get("nativeLevelIds", [])
            if row.get("eventKindAmbiguous") or len(candidates) > 1:
                row["status"] = "ambiguous_map_identity"
            else:
                row["status"] = "identity_only" if candidates else "unmapped_event"
            rows.append(row)
    return rows


def _read_upgrades(profile):
    rows = []
    for entry in _items(profile.get("plis", []), "plis"):
        entry = _object(entry, "plis row")
        rows.append((
            _integer(entry.get("p"), "plis.p"),
            _integer(entry.get("l"), "plis.l", minimum=-1, maximum=MAX_COUNTER - 1),
            _integer(entry.get("x"), "plis.x"),
            _integer(entry.get("m"), "plis.m"),
        ))
    return rows


def build_migration(profile, mapping, crosswalk):
    if type(profile.get("v")) is not int or profile["v"] != 9:
        raise ValueError("unsupported Android PlayerInfo version (expected 9)")
    progress = {"version": 1, "updated": 0, "keys": 0, "coins": 0,
                "purchases": [], "seeds": [], "levels": {}}
    currency = {}
    for source_field, destination in (("c", "coins"), ("g", "gems")):
        row = {"sourceField": source_field, "status": "missing"}
        if source_field in profile:
            value = _integer(profile[source_field], destination)
            progress[destination] = value
            row.update(value=value, status="imported")
        currency[destination] = row

    owned = {_integer(number, "p ID") for number in _items(profile.get("p"), "p")}
    ownership = [_resolved_plant(mapping, number) for number in sorted(owned)]
    for row in ownership:
        if row["status"] == "mapped":
            row["status"] = "imported"
    progress["unlockedPlants"] = sorted({row["clientId"] for row in ownership if "clientId" in row})

    plant_progress = []
    levels = {}
    packets = {}
    upgrades = _read_upgrades(profile)
    count_by_id = Counter(android_id for android_id, *_ in upgrades)
    count_by_client = Counter(
        candidate["clientId"] for android_id in count_by_id
        if (candidate := _resolved_plant(mapping, android_id)).get("clientId")
    )
    for android_id, level_index, seeds, mastery in sorted(upgrades):
        row = _resolved_plant(mapping, android_id)
        client = row.get("clientId")
        row.update(levelIndex=level_index, seedPackets=seeds, mastery=mastery,
                   masteryStatus="unsupported" if mastery else "zero")
        if count_by_id[android_id] > 1:
            row.update(levelStatus="duplicate_android_record", packetStatus="duplicate_android_record")
        elif client is None:
            row.update(levelStatus=row["status"], packetStatus=row["status"])
        elif count_by_client[client] > 1:
            row.update(levelStatus="ambiguous_client_plant", packetStatus="ambiguous_client_plant")
        else:
            row["levelStatus"] = "no_upgrade_record"
            if level_index >= 0:
                if android_id in owned:
                    levels[client] = level_index + 1
                    row.update(levelStatus="imported", clientLevel=levels[client])
                else:
                    row["levelStatus"] = "plant_not_in_ownership_list"
            row["packetStatus"] = "zero"
            if seeds > MAX_PACKETS:
                row["packetStatus"] = "exceeds_client_limit"
            elif seeds:
                packets[client] = seeds
                row["packetStatus"] = "imported"
        plant_progress.append(row)
    if levels:
        progress["plantLevels"] = levels
    if packets:
        progress["seedPackets"] = packets

    map_events = _map_audit(profile, crosswalk)
    report = {
        "profileVersion": profile["v"],
        "ownedSourceCount": len(owned),
        "ownedClientCount": len(progress["unlockedPlants"]),
        "ownership": ownership,
        "plantProgress": plant_progress,
        "currency": currency,
        "mapEvents": map_events,
        "mapEventCounts": dict(Counter(row["status"] for row in map_events)),
        "unmigrated": {
            "levelCompletion": "wmed event identity alone cannot establish a win",
            "stars": "PC goals are specific to the Reimagined client",
            "attemptsBestTimeAndLastLevel": "no verified matching fields",
            "otherPlayerInfoFields": sorted(set(profile) - {"v", "p", "plis", "c", "g", "wmed"}),
        },
    }
    return progress, report


def _json_bytes(value):
    return (json.dumps(value, indent=2, sort_keys=True, ensure_ascii=True) + "\n").encode("utf-8")


def _create_progress(destination, payload):
    # Stage on the destination filesystem. Both operations fail if the destination exists,
    # even when a second process creates it after this one has validated the source.
    descriptor, temp_name = tempfile.mkstemp(prefix=".android-progress-", dir=destination.parent)
    temp = Path(temp_name)
    try:
        with os.fdopen(descriptor, "wb") as staged:
            staged.write(payload)
            staged.flush()
            os.fsync(staged.fileno())
        if os.name == "nt":
            temp.rename(destination)
        else:
            os.link(temp, destination)
    finally:
        temp.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="read-only Android ppshuttle.dat")
    parser.add_argument("--output", type=Path, help="create a new progress.json; omit for audit only")
    parser.add_argument("--content", type=Path, default=ROOT / "content")
    installed_map = ROOT / "generated/id_mapping.csv"
    source_map = ROOT / "native/generated/id_mapping.csv"
    parser.add_argument("--plant-map", type=Path, default=installed_map if installed_map.is_file() else source_map,
                        help="generated plant ID CSV from the matching SHUTTLE data pack")
    parser.add_argument("--map-crosswalk", type=Path, help="optional world/event crosswalk for the audit")
    decoder_default = ROOT.parent.parent / "work/deps/pyvz2-main/OBBEdit/libraries"
    parser.add_argument("--decoder-dir", type=Path,
                        default=Path(os.environ.get("PVZ2_PYVZ2_DIR") or decoder_default),
                        help="directory containing the separately installed pyvz2rton.py")
    args = parser.parse_args()
    try:
        profile, source = read_android_save(args.source, args.decoder_dir)
        mapping = read_plant_mapping(args.plant_map, args.content / "plants.json")
        crosswalk = read_map_crosswalk(args.map_crosswalk, args.content) if args.map_crosswalk else {}
        progress, report = build_migration(profile, mapping, crosswalk)
        payload = _json_bytes(progress)
        report["source"] = source
        report["progressSha256"] = hashlib.sha256(payload).hexdigest()
        if args.output is not None:
            _create_progress(args.output, payload)
        sys.stdout.buffer.write(_json_bytes(report))
    except (OSError, ValueError, TypeError, KeyError) as error:
        sys.exit(f"Android save import: {error}")


if __name__ == "__main__":
    main()
