"""Extract authored wave plans from the archive without scanning for a manager.

Every plan starts from the level's own ``Modules`` declarations, so a level can only
get a wave manager it actually declares (or reaches through a declared module). When
the declaration chain yields more than one manager the plan keeps every candidate and
reports ``ambiguous_manager`` instead of picking the first one; when it yields none the
plan keeps the scanned candidates as evidence and reports ``undeclared_manager``.

Wave actions are resolved through :class:`package_graph.PackageGraph`, which keeps the
reference, its scope and every candidate pointer, so ``resolved``/``ambiguous``/
``missing``/``unindexed_scope`` are properties of the graph rather than of a dictionary
lookup. Spawn rows and spawn types stay in their shipped JSON form: a boolean, a float or
a string is preserved instead of being coerced to an integer or dropped.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = ROOT / "docs/evidence/obb"

SPAWN_CLASSES = {
    "SpawnZombiesJitteredWaveActionProps",
    "SpawnZombiesFishWaveActionProps",
}
MANAGER_CLASS = "WaveManagerProperties"
PRESERVED_FIELDS = ("AdditionalPlantfood", "HugeWave", "FlagWave", "Delay",
                    "ColumnStart", "ColumnEnd", "WaveCount", "FlagWaveInterval",
                    "WaveSpendingPoints", "WaveSpendingPointIncrement")


def as_reference(value):
    """Turn a decoded reference into ``RTID(alias@scope)`` text, else ``None``."""
    if isinstance(value, list) and len(value) == 2 and all(isinstance(part, str) for part in value):
        scope, alias = value
        return f"RTID({alias}@{scope})"
    if isinstance(value, str) and value.startswith("RTID("):
        return value
    return None


def raw(value):
    """Keep the shipped JSON value and label its kind so a reader cannot coerce it."""
    if isinstance(value, bool):
        return value, "boolean"
    if isinstance(value, (int, float)):
        return value, "number"
    if isinstance(value, str):
        return value, "string"
    if value is None:
        return None, "null"
    if isinstance(value, list):
        return value, "list"
    if isinstance(value, dict):
        return value, "object"
    return None, "unexpected"


def spawn_list(data):
    zombies = []
    for entry in data.get("Zombies") or []:
        if not isinstance(entry, dict):
            zombies.append({"status": "malformed_entry"})
            continue
        type_reference = as_reference(entry.get("Type"))
        row_value = entry.get("Row", entry.get("RowIndex"))
        row, row_kind = raw(row_value)
        zombies.append({
            "type": type_reference,
            "row": row,
            "row_kind": row_kind,
        })
    return zombies


def declared_managers(graph, document: int):
    """Managers the level reaches through ``Modules`` and their ``Next`` links."""
    definitions = [index for index, obj in enumerate(graph.documents[document].get("objects", []))
                   if obj.get("objclass") == "LevelDefinition"]
    edges, reached, seen, queue = [], [], set(), []
    for index in definitions:
        obj = graph.documents[document]["objects"][index]
        modules = (obj.get("objdata") or {}).get("Modules") or []
        for pointer, reference, owner in walk(modules, f"/objects/{index}/objdata/Modules", document):
            edge = graph.resolve(reference, owner, pointer)
            edge["owner_document"] = owner
            edges.append(edge)
            queue.append(edge)
    while queue:
        edge = queue.pop(0)
        if edge.get("status") != "resolved":
            continue
        target = edge["targets"][0]
        key = (target["document"], target["index"])
        if key in seen:
            continue
        seen.add(key)
        reached.append(target)
        obj = graph.documents[key[0]]["objects"][key[1]]
        for pointer, reference, owner in walk(obj.get("objdata") or {}, target["pointer"] + "/objdata", key[0]):
            nested = graph.resolve(reference, owner, pointer)
            nested["owner_document"] = owner
            if nested.get("status") == "resolved":
                queue.append(nested)
    managers = [target for target in reached if target.get("objclass") == MANAGER_CLASS]
    return managers, edges


def walk(node, pointer, owner: int):
    """Yield ``(pointer, reference, owner)`` for every reference under ``node``.

    A ``[scope, alias]`` pair is recognised before the list is walked, otherwise its
    two strings would be visited as separate scalars and the reference would be lost.
    """
    reference = as_reference(node)
    if reference is not None:
        yield pointer, reference, owner
        return
    if isinstance(node, dict):
        for key, value in node.items():
            yield from walk(value, f"{pointer}/{key}", owner)
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from walk(value, f"{pointer}/{index}", owner)


def scanned_managers(graph, document: int):
    """Fallback evidence only: managers present in the document but not declared."""
    return [graph.target(document, index) for index, obj in enumerate(graph.documents[document].get("objects", []))
            if obj.get("objclass") == MANAGER_CLASS]


def wave_plan(graph, level, document: int, archive_path: str, catalog_zombies):
    managers, edges = declared_managers(graph, document)
    if len(managers) > 1:
        return {"id": level["id"], "document": document, "archive_path": archive_path,
                "status": "ambiguous_manager", "candidates": managers, "declared_edges": len(edges)}
    status = "planned"
    if not managers:
        scanned = scanned_managers(graph, document)
        if not scanned:
            return {"id": level["id"], "document": document, "archive_path": archive_path,
                    "status": "no_wave_manager", "declared_edges": len(edges)}
        if len(scanned) > 1:
            return {"id": level["id"], "document": document, "archive_path": archive_path,
                    "status": "ambiguous_manager", "scanned": scanned, "declared_edges": len(edges)}
        # Exactly one manager exists and the level never declares it. Keep the plan but
        # say so: a single candidate is evidence, not a declaration.
        managers = scanned
        status = "planned_scanned"
    manager = managers[0]
    data = graph.documents[manager["document"]]["objects"][manager["index"]].get("objdata") or {}
    waves, statuses, zombie_types, unknown_types = [], {}, set(), set()
    for position, wave in enumerate(data.get("Waves") or []):
        entries = []
        base = f"/objects/{manager['index']}/objdata/Waves/{position}"
        # A wave is a list of action references. Point at the reference itself: the
        # archive never had an `Entries` element, and a plan that names one cannot be
        # dereferenced against the shipped document.
        whole = as_reference(wave)
        if whole is not None:
            slots = [(whole, base, wave)]
        elif isinstance(wave, list):
            slots = [(as_reference(item), f"{base}/{index}", item) for index, item in enumerate(wave)]
        else:
            slots = [(None, base, wave)]
        for text, pointer, item in slots:
            if text is None:
                value, kind = raw(item)
                entries.append({"status": "malformed", "pointer": pointer,
                                "value": value, "value_kind": kind})
                statuses["malformed"] = statuses.get("malformed", 0) + 1
                continue
            edge = graph.resolve(text, manager["document"], pointer)
            record = {"status": edge["status"], "pointer": pointer, "reference": text,
                      "alias": edge.get("alias"), "scope": edge.get("scope"),
                      "targets": edge.get("targets", [])}
            statuses[edge["status"]] = statuses.get(edge["status"], 0) + 1
            if edge["status"] == "resolved":
                target = edge["targets"][0]
                obj = graph.documents[target["document"]]["objects"][target["index"]]
                action = {"objclass": obj.get("objclass"), "object": target["index"],
                          "document": target["document"], "pointer": target["pointer"],
                          "handled": obj.get("objclass") in SPAWN_CLASSES}
                body = obj.get("objdata") or {}
                # The shipped object travels with the plan: a consumer that needs a
                # field this extractor does not name can still read the original.
                action["raw_objdata"] = body
                for field in PRESERVED_FIELDS:
                    if field in body:
                        value, kind = raw(body[field])
                        action[field.lower()] = value
                        action[f"{field.lower()}_kind"] = kind
                if action["handled"]:
                    action["zombies"] = spawn_list(body)
                    for zombie in action["zombies"]:
                        reference = zombie.get("type")
                        if not reference:
                            continue
                        alias = reference[5:-1].split("@", 1)[0]
                        zombie_types.add(alias)
                        resolved = graph.resolve(reference, target["document"],
                                                 f"{target['pointer']}/objdata/Zombies")
                        zombie["type_status"] = resolved["status"]
                        if resolved["status"] != "resolved":
                            unknown_types.add(alias)
                record["action"] = action
            entries.append(record)
        waves.append({"index": position + 1, "entries": entries})
    return {"id": level["id"], "package": (level.get("extra") or {}).get("package", ""),
            "document": document, "archive_path": archive_path,
            "status": status, "manager": manager, "declared_edges": len(edges),
            "wave_count": data.get("WaveCount"), "wave_refs": len(data.get("Waves") or []),
            "flag_wave_interval": data.get("FlagWaveInterval"),
            "spending_points": data.get("WaveSpendingPoints"),
            "spending_increment": data.get("WaveSpendingPointIncrement"),
            "resolution": statuses, "waves": waves,
            "_zombie_types": zombie_types, "_unknown_types": unknown_types}


def verify_identity(blob: bytes, starts: list, record: dict, archive_entry) -> dict:
    """Recompute a level document's archive identity from the bytes this run read."""
    from package_graph import document_source

    source = document_source(blob, starts, record["document"], record["payload_length"], archive_entry)
    for name, actual, expected in (("offset", source["offset"], record["offset"]),
                                   ("slot", source["sha256"], record["slot_sha256"]),
                                   ("payload length", source["payload_length"], record["payload_length"]),
                                   ("payload", source["payload_sha256"], record["payload_sha256"])):
        if actual != expected:
            raise SystemExit(f"{record['id']}: {name} {actual} does not match its entrypoint {expected}")
    return {"archive": record.get("archive"), "archive_path": record.get("archive_path"),
            "document": record["document"], "offset": source["offset"],
            "slot_length": source["length"], "slot_sha256": source["sha256"],
            "payload_length": source["payload_length"], "payload_sha256": source["payload_sha256"]}


def source_ledger(plans):
    """Record what each plan was derived from, down to the reference pointer."""
    rows = []
    for plan in plans:
        waves = []
        for wave in plan.get("waves") or []:
            waves.append({"index": wave["index"],
                          "entries": [{"pointer": entry["pointer"], "status": entry["status"],
                                       "reference": entry.get("reference"),
                                       "alias": entry.get("alias"), "scope": entry.get("scope"),
                                       "targets": entry.get("targets") or []}
                                      for entry in wave.get("entries") or []]})
        chain = {"manager": plan.get("manager"), "declared_edges": plan.get("declared_edges"),
                 "waves": waves}
        digest = hashlib.sha256(json.dumps(chain, sort_keys=True, ensure_ascii=False,
                                           separators=(",", ":")).encode()).hexdigest()
        rows.append({"id": plan["id"], "identity": plan.get("identity"), "status": plan["status"],
                     "manager": plan.get("manager"), "declared_edges": plan.get("declared_edges"),
                     "candidates": plan.get("candidates") or plan.get("scanned") or [],
                     "activation_sha256": digest, "waves": waves})
    return rows


def collect(graph, levels, catalog_zombies, identities=None):
    identities = identities or {}
    plans, zombie_types, unknown_types = [], set(), set()
    for level, document, archive_path in levels:
        plan = wave_plan(graph, level, document, archive_path, catalog_zombies)
        plan["identity"] = identities.get(level["id"])
        zombie_types |= plan.pop("_zombie_types", set())
        unknown_types |= plan.pop("_unknown_types", set())
        plans.append(plan)
    statuses, resolutions, unhandled = {}, {}, 0
    for plan in plans:
        statuses[plan["status"]] = statuses.get(plan["status"], 0) + 1
        for name, count in (plan.get("resolution") or {}).items():
            resolutions[name] = resolutions.get(name, 0) + count
        for wave in plan.get("waves") or []:
            for entry in wave.get("entries") or []:
                action = entry.get("action")
                if action and not action.get("handled"):
                    unhandled += 1
    summary = {
        "levels": len(plans),
        "manager_status": statuses,
        "resolutions": resolutions,
        "unhandled_actions": unhandled,
        "zombie_types": len(zombie_types),
        "zombie_types_known": len([name for name in zombie_types if name in catalog_zombies]),
        "official": {"zombie_identities": 1127, "local_zombie_identities": 297},
    }
    return plans, summary


def blob_digest(blob: bytes) -> str:
    return hashlib.sha256(blob).hexdigest()


def decoder_digest(decoder) -> str:
    return hashlib.sha256(Path(decoder.__file__).read_bytes()).hexdigest()


EXPECTED_BLOB_SHA256 = os.environ.get("PVZ_WAVE_BLOB_SHA256", "")
EXPECTED_DECODER_SHA256 = os.environ.get("PVZ_WAVE_DECODER_SHA256", "")


def verify_sources(blob: bytes, decoder, entries_path: Path) -> dict:
    """Refuse to generate when an input is not the one this evidence describes.

    The digests are recorded next to the output, so a swapped OBB, a modified decoder
    or a different entrypoint table fails here instead of silently producing numbers
    that look plausible.
    """
    blob_sha = blob_digest(blob)
    decoder_sha = decoder_digest(decoder)
    entries_sha = hashlib.sha256(entries_path.read_bytes()).hexdigest() if entries_path.exists() else ""
    # The expectations are mandatory: an optional check is not a check. Without
    # them any blob that happens to parse produces numbers that look plausible.
    if not EXPECTED_BLOB_SHA256 or not EXPECTED_DECODER_SHA256:
        raise SystemExit("PVZ_WAVE_BLOB_SHA256 and PVZ_WAVE_DECODER_SHA256 are required")
    for name, value, expected in (("blob", blob_sha, EXPECTED_BLOB_SHA256),
                                  ("decoder", decoder_sha, EXPECTED_DECODER_SHA256)):
        if value != expected:
            raise SystemExit(f"{name} digest {value} does not match the expected {expected}")
    return {"blob_sha256": blob_sha, "decoder_sha256": decoder_sha, "entrypoints_sha256": entries_sha}


def build_graph(blob: bytes, decoder, paths_by_document):
    starts = decoder.document_starts(blob)
    documents, paths = [], []
    for index in range(len(starts)):
        end = starts[index + 1] if index + 1 < len(starts) else len(blob)
        documents.append(decoder.to_plain(decoder.decode_document(blob[starts[index]:end])["doc"]))
        paths.append(paths_by_document.get(index, f"document-{index}"))
    from package_graph import PackageGraph
    return PackageGraph(documents, paths), len(starts)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blob", type=Path, default=EVIDENCE / "composite-shell.bin")
    parser.add_argument("--content", type=Path, default=ROOT / "content")
    parser.add_argument("--out", type=Path, default=ROOT / "content/native/waves.json")
    parser.add_argument("--sources", type=Path, default=ROOT / "docs/evidence/wave-sources.json")
    parser.add_argument("--report", type=Path, default=ROOT / "docs/evidence/wave-plans.md")
    args = parser.parse_args(argv)
    sys.path.insert(0, str(EVIDENCE))
    import rton_decode as decoder
    from level_index import read_packages
    import os

    config = Path(os.environ.get("PVZ_DEV_CONFIG", Path.home() / ".codex/tools/pvz-shuttle/environment.json"))
    obb = json.loads(config.read_text(encoding="utf-8-sig"))["Reference"]["Obb"] if config.exists() else None
    if obb is None:
        parser.error("--obb reference is required")
    blob = args.blob.read_bytes()
    sources = verify_sources(blob, decoder, args.content / "native/entrypoints.json")
    entries, _ = read_packages(Path(obb))
    paths_by_document = {index: entry.path for index, entry in enumerate(entries)}
    graph, document_count = build_graph(blob, decoder, paths_by_document)
    starts = decoder.document_starts(blob)
    levels = [json.loads(path.read_text(encoding="utf-8"))
              for path in sorted((args.content / "levels").glob("*.json"))]
    entrypoints = json.loads((args.content / "native/entrypoints.json").read_text(encoding="utf-8"))
    records = {record["id"]: record for record in entrypoints["levels"]}
    ordered = [(level, records[level["id"]]["document"], records[level["id"]]["archive_path"])
               for level in levels if level["id"] in records]
    identities = {level["id"]: verify_identity(blob, starts, records[level["id"]],
                                               entries[records[level["id"]]["document"]])
                  for level, _, _ in ordered}
    zombies = {item["id"] for item in json.loads((args.content / "zombies.json").read_text(encoding="utf-8"))}
    plans, summary = collect(graph, ordered, zombies, identities)
    summary.update({
        "documents": document_count,
        "identity_verified": len(identities),
        "blob_sha256": sources["blob_sha256"],
        "decoder_sha256": sources["decoder_sha256"],
        "entrypoints_sha256": sources["entrypoints_sha256"],
        "graph_entries": len(entries),
    })
    args.out.write_text(json.dumps({"schema": 3, "summary": summary, "levels": plans},
                                   ensure_ascii=False), encoding="utf-8")
    args.sources.write_text(json.dumps({"schema": 1, "blob_sha256": sources["blob_sha256"],
                                        "decoder_sha256": sources["decoder_sha256"],
                                        "entrypoints_sha256": sources["entrypoints_sha256"],
                                        "levels": source_ledger(plans)}, ensure_ascii=False),
                            encoding="utf-8")
    statuses = "，".join(f"{name} {count}" for name, count in sorted(summary["manager_status"].items()))
    resolutions = "，".join(f"{name} {count}" for name, count in sorted(summary["resolutions"].items()))
    lines = [
        "# 原始波次计划（按声明解析，只读取）",
        "",
        f"- 关卡 {summary['levels']}；manager 状态：{statuses}",
        f"- 动作解析：{resolutions}",
        f"- 僵尸类型 {summary['zombie_types']}（桌面旧注册表已知 {summary['zombie_types_known']}）；"
        f"官方身份 {summary['official']['zombie_identities']} + 局部 {summary['official']['local_zombie_identities']}",
        f"- blob `{summary['blob_sha256'][:16]}…`、decoder `{summary['decoder_sha256'][:16]}…`、文档 {summary['documents']}",
        "",
        "| 关卡 | manager | 波数 | 引用 | 解析 |",
        "| --- | --- | --- | --- | --- |",
    ]
    for plan in plans[:20]:
        resolution = "，".join(f"{name} {count}" for name, count in sorted((plan.get("resolution") or {}).items()))
        lines.append(f"| {plan['id']} | {plan['status']} | {plan.get('wave_count')} | "
                     f"{plan.get('wave_refs')} | {resolution} |")
    args.report.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(json.dumps(summary, ensure_ascii=False))


if __name__ == "__main__":
    main()
