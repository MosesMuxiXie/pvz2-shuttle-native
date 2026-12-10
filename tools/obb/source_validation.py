"""Verify recorded source identities against the bytes that claim them.

The generated tables name a document, an object pointer and a slot/payload digest
for every row. Those identities were copied from the archive at generation time,
which proves nothing on its own: a self-consistent table can describe a file that
never existed. This module re-derives every claim from the decompressed archive
stream (Task 3 step 5, shared with Task 4) so a reviewer can tell "the archive says
this" from "the generator said this".

Nothing here reads the APK or contacts a device: the input is the same decompressed
RTON stream the generator consumed, pinned by its SHA-256.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import re
import struct
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "docs" / "evidence" / "obb"))
sys.path.insert(0, str(ROOT / "tools" / "obb"))

import rton_decode as R  # noqa: E402
import package_graph  # noqa: E402
import sun_droppers  # noqa: E402

DROPPER = "SunDropperProperties"
FIELDS = {
    "InitialSunDropDelay": "initial_delay",
    "SunCountdownBase": "countdown_base",
    "SunCountdownRange": "countdown_range",
    "SunCountdownIncreasePerSun": "increase_per_sun",
    "SunCountdownMax": "countdown_max",
}
STATUSES = ("resolved", "unresolved", "ambiguous", "no_dropper_declared")


def sha256_bytes(payload: bytes) -> str:
    return hashlib.sha256(payload).hexdigest()


def sha256_file(path: pathlib.Path) -> str:
    return sha256_bytes(pathlib.Path(path).read_bytes())


def load_json(path: pathlib.Path):
    return json.loads(pathlib.Path(path).read_text(encoding="utf-8"))


def typed(value):
    """Keep the shipped JSON type next to the value, as the tables do."""
    if isinstance(value, bool):
        return value, "boolean"
    if isinstance(value, (int, float)):
        return value, "number"
    if isinstance(value, str):
        return value, "string"
    if value is None:
        return None, "null"
    return None, "unexpected"


_DECODED: dict[str, tuple] = {}


def decode_archive(blob: bytes):
    """Document starts plus every decoded document, in archive order.

    Decoding the whole stream costs seconds, and every check in a session asks for
    the same bytes, so the result is kept next to the digest that produced it.
    """
    digest = sha256_bytes(blob)
    if digest not in _DECODED:
        starts = R.document_starts(blob)
        documents = [R.to_compare(R.decode_document(raw)["doc"]) for _, raw in R.find_documents(blob)]
        if len(starts) != len(documents):
            raise ValueError(f"{len(documents)} documents decoded for {len(starts)} aligned slots")
        _DECODED[digest] = (starts, documents)
    return _DECODED[digest]


def object_at(document: dict, pointer: str):
    """Resolve "/objects/N" without guessing at any other pointer shape."""
    parts = [part for part in pointer.split("/") if part]
    if len(parts) != 2 or parts[0] != "objects" or not parts[1].isdigit():
        raise ValueError(f"unsupported pointer {pointer!r}")
    objects = document.get("objects") or []
    index = int(parts[1])
    if index >= len(objects):
        raise ValueError(f"pointer {pointer!r} is outside its document")
    return objects[index]


def dropper_values(obj: dict) -> dict:
    """The five shipped numbers, in the plain shape the manifest records.

    Types are checked by the generator's typed table; here the question is whether
    the archive still holds the numbers that were recorded.
    """
    data = obj.get("objdata") or {}
    return {recorded: typed(data.get(shipped))[0] for shipped, recorded in FIELDS.items()}


def same_value(left, right) -> bool:
    """Equality that also refuses 0 for false: a type swap is a data change."""
    return type(left) is type(right) and left == right


def archive_directory(obb_path) -> tuple[list[dict], dict]:
    """The archive's own directory: path, start, slot and payload per document.

    Slots are the distance between adjacent starts (the last one runs to the end of the
    stream), so none of these numbers is copied from a table the generator wrote: this is
    the file the engine would actually read.
    """
    from level_index import read_packages  # local: parsing the directory is optional

    entries, metadata = read_packages(pathlib.Path(obb_path))
    stream_bytes = metadata["decompressed_stream_bytes"]
    directory = []
    for index, entry in enumerate(entries):
        end = entries[index + 1].offset if index + 1 < len(entries) else stream_bytes
        directory.append({"path": entry.path, "offset": entry.offset,
                          "slot_length": end - entry.offset, "payload_length": entry.size})
    return directory, metadata


def archive_paths(obb_path, count: int) -> list[str]:
    """The path table as the archive directory spells it, not as a table restates it."""
    directory, _ = archive_directory(obb_path)
    paths = [f"PACKAGES/UNIDENTIFIED-{index}.RTON" for index in range(count)]
    for index, entry in enumerate(directory):
        if index < count:
            paths[index] = entry["path"]
    return paths


def rebuild(blob: bytes, entries: list[dict], paths: list[str] | None = None) -> dict:
    """Walk every level's Modules again and derive the four states from scratch.

    The manifest is not consulted: the answers below come from the decoded stream and
    the same walk the engine's data comes from, which is what makes them evidence
    rather than a restatement of whatever the generator wrote down. Without an archive
    directory the namespace table falls back to the recorded paths, and the report says
    so, because two halves of one table agreeing is weaker evidence.
    """
    _starts, documents = decode_archive(blob)
    if paths is None:
        paths = [f"PACKAGES/UNIDENTIFIED-{index}.RTON" for index in range(len(documents))]
        for entry in entries:
            index = entry.get("document")
            if isinstance(index, int) and 0 <= index < len(paths):
                paths[index] = entry.get("archive_path") or paths[index]
    graph = package_graph.PackageGraph(documents, paths)
    declared = sun_droppers.declared_classes(documents)
    rebuilt = {}
    for entry in entries:
        index = entry.get("document")
        if not isinstance(index, int) or not 0 <= index < len(documents):
            continue
        droppers, _producers, edges = sun_droppers.resolve(graph, index)
        status, evidence = sun_droppers.status_of(droppers, edges, declared=declared, graph=graph)
        candidates = [{"document": dropper["document"], "object": dropper["object"],
                       "pointer": dropper["pointer"],
                       "values": {name: cell["value"] for name, cell in dropper["fields"].items()},
                       "kinds": {name: cell["kind"] for name, cell in dropper["fields"].items()}}
                      for dropper in droppers]
        chain = sun_droppers.necessary(edges)
        rebuilt[entry.get("id")] = {
            "document": index, "status": status, "candidates": candidates,
            "activation_sha256": sha256_bytes(json.dumps(
                chain, sort_keys=True, ensure_ascii=False, separators=(",", ":")).encode()),
            "edges": chain,
            "declared": bool(chain), "evidence": bool(evidence),
        }
    return rebuilt


def payload_is_tight(slot: bytes, used: int) -> bool:
    """True when the decoder needs exactly `used` bytes: one fewer must fail."""
    try:
        R.decode_document(slot[:used])
    except Exception:  # noqa: BLE001 - a decoder refusal is the answer here
        return False
    try:
        R.decode_document(slot[:used - 1])
    except Exception:  # noqa: BLE001
        return True
    return False


def verify(blob_path, manifest_path, ledger_path=None, decoder_path=None,
           entries_path=None, obb_path=None, mode="full", *,
           expected_entries_sha256=None) -> dict:
    """Re-derive every recorded identity and report what does not hold.

    `full` is the only mode that can report a complete pass: it needs the archive
    directory, the entry table and the decoder, because the identities under test were
    derived from them. `partial` re-checks whatever it was given and says so.

    `expected_entries_sha256` is the digest of the entry table as recorded by an approved
    build record. It is never derived from the table under test, so a table edited in
    place cannot vouch for itself (W12-02).

    Unreadable inputs and undecodable archives are findings about the inputs and come back
    as errors with `complete` false; a checker that raises FileNotFoundError instead tells
    the caller nothing about the claim under test (W12-04). Anything that is not an I/O or
    format failure is still a bug and still raises.
    """
    report = {"errors": [], "checked": {}, "blob_sha256": None,
              "mode": mode, "missing": [], "complete": False}
    try:
        _verify(report, blob_path, manifest_path, ledger_path, decoder_path, entries_path,
                obb_path, mode, expected_entries_sha256)
    except (OSError, ValueError, struct.error, zlib.error, R.RtonError) as failure:
        report["complete"] = False
        report["errors"].append(f"{type(failure).__name__}: {failure}")
    return report


def row_problem(rows, required, kind, integers=(), tokens=(), texts=(), names=()) -> str | None:
    """The first structural fault in a table, named, or None when every row fits.

    Rows are checked before anything reads them: a null entry, a `slot_length` holding a
    string, an empty id list or a candidate list of nulls is a malformed input, not a
    checker crash (W12-04). ``names`` fields are one non-empty string and nothing else —
    a list of one name is still not a name (round-16 Task 3B); ``tokens`` allow an id or a
    list of ids, and ``texts`` are single non-empty strings.
    """
    for index, row in enumerate(rows):
        if not isinstance(row, dict):
            return f"{kind} row {index} is not an object: {row!r}"
        for field in required:
            if field not in row:
                return f"{kind} row {index} has no {field}"
        for field in integers:
            value = row[field]
            if not isinstance(value, int) or isinstance(value, bool) or value < 0:
                return f"{kind} row {index} has a {field} that is not a count: {value!r}"
        for field in names:
            value = row[field]
            if not isinstance(value, str) or not value:
                return f"{kind} row {index} has a {field} that is not a name: {value!r}"
        for field in tokens:
            value = row[field]
            if isinstance(value, str):
                if not value:
                    return f"{kind} row {index} has an empty {field}"
                continue
            if not isinstance(value, list) or not value:
                return f"{kind} row {index} has a {field} that is not an id: {value!r}"
            if not all(isinstance(part, str) and part for part in value):
                return f"{kind} row {index} has a {field} list with a non-id: {value!r}"
        for field in texts:
            value = row[field]
            if not isinstance(value, str) or not value:
                return f"{kind} row {index} has a {field} that is not a path: {value!r}"
    return None


POINTER = re.compile(r"^/objects/\d+(/|$)")


def pointer_problem(value, label) -> str | None:
    """A pointer names an object in a document and nothing else."""
    if not isinstance(value, str) or not POINTER.match(value):
        return f"{label} is not an object pointer: {value!r}"
    return None


def candidate_problem(candidates, name) -> str | None:
    """The objects a row says it reaches, validated before the decoder reads them."""
    if not isinstance(candidates, list):
        return f"{name}: candidates is not a list: {candidates!r}"
    for index, candidate in enumerate(candidates):
        label = f"{name}: candidate {index}"
        if not isinstance(candidate, dict):
            return f"{label} is not an object: {candidate!r}"
        for field in ("document", "object"):
            if field not in candidate:
                return f"{label} has no {field}"
            value = candidate[field]
            if not isinstance(value, int) or isinstance(value, bool) or value < 0:
                return f"{label} has a {field} that is not a count: {value!r}"
        problem = pointer_problem(candidate.get("pointer"), f"{label} pointer")
        if problem:
            return problem
        for field in ("values", "kinds"):
            if field in candidate and not isinstance(candidate[field], dict):
                return f"{label} has {field} that is not an object: {candidate[field]!r}"
    return None


def dropper_problem(droppers, name) -> str | None:
    """The dropper pointers a ledger row keeps, before they are compared field by field."""
    if not isinstance(droppers, list):
        return f"{name}: droppers is not a list: {droppers!r}"
    for index, dropper in enumerate(droppers):
        label = f"{name}: dropper {index}"
        if not isinstance(dropper, dict):
            return f"{label} is not an object: {dropper!r}"
        for field in ("document", "object"):
            if field not in dropper:
                return f"{label} has no {field}"
            value = dropper[field]
            if not isinstance(value, int) or isinstance(value, bool) or value < 0:
                return f"{label} has a {field} that is not a count: {value!r}"
        problem = pointer_problem(dropper.get("pointer"), f"{label} pointer")
        if problem:
            return problem
    return None


def declared_problem(edges, name) -> str | None:
    """The reference edges a ledger row records, validated before they are walked."""
    if not isinstance(edges, list):
        return f"{name}: declared is not a list: {edges!r}"
    for index, edge in enumerate(edges):
        label = f"{name}: declared edge {index}"
        if not isinstance(edge, dict):
            return f"{label} is not an object: {edge!r}"
        for field in ("document", "pointer", "status", "reference"):
            if field not in edge:
                return f"{label} has no {field}"
        value = edge["document"]
        if not isinstance(value, int) or isinstance(value, bool) or value < 0:
            return f"{label} has a document that is not a count: {value!r}"
        problem = pointer_problem(edge["pointer"], f"{label} pointer")
        if problem:
            return problem
        if not isinstance(edge["status"], str) or not edge["status"]:
            return f"{label} has a status that is not a name: {edge['status']!r}"
        if not isinstance(edge["reference"], str) or not edge["reference"]:
            return f"{label} has a reference that is not a path: {edge['reference']!r}"
        for field in ("alias", "scope"):
            if edge.get(field) is not None and not isinstance(edge[field], str):
                return f"{label} has a {field} that is not a name: {edge[field]!r}"
        targets = edge.get("targets", [])
        if not isinstance(targets, list):
            return f"{label} has targets that are not a list: {targets!r}"
        for position, target in enumerate(targets):
            if not isinstance(target, dict):
                return f"{label} target {position} is not an object: {target!r}"
            target_document = target.get("document")
            if not isinstance(target_document, int) or isinstance(target_document, bool) \
                    or target_document < 0:
                return f"{label} target {position} has no document count"
            problem = pointer_problem(target.get("pointer"),
                                      f"{label} target {position} pointer")
            if problem:
                return problem
    return None


def _verify(report, blob_path, manifest_path, ledger_path, decoder_path, entries_path,
            obb_path, mode, expected_entries_sha256) -> None:
    if mode not in ("full", "partial"):
        report["errors"].append(f"unknown verification mode {mode!r}")
        return
    for name, value in (("decoder", decoder_path), ("entries", entries_path),
                        ("obb", obb_path), ("ledger", ledger_path)):
        if value is None:
            report["missing"].append(name)
    if mode == "full" and report["missing"]:
        report["errors"].append(
            "full verification needs " + ", ".join(report["missing"])
            + "; pass --mode partial to re-check only what is available")
        return
    blob = pathlib.Path(blob_path).read_bytes()
    digest = sha256_bytes(blob)
    report["blob_sha256"] = digest
    manifest = load_json(manifest_path)
    if not isinstance(manifest, dict):
        report["errors"].append("the source manifest is not an object")
        return
    if manifest.get("schema") != 2:
        report["errors"].append("the source manifest is not schema 2")
        return
    manifest_rows = manifest.get("entries")
    if not isinstance(manifest_rows, list):
        report["errors"].append("the source manifest has no entries array")
        return
    fault = row_problem(manifest_rows, ("id", "document", "archive_path", "offset",
                                        "slot_length", "payload_length"),
                        "the source manifest", integers=("document", "offset", "slot_length",
                                                         "payload_length"),
                        names=("id",), texts=("archive_path",))
    if fault:
        report["errors"].append(fault)
        return
    for row in manifest_rows:
        problem = candidate_problem(row.get("candidates", []), f"{row['id']}")
        if problem:
            report["errors"].append(problem)
            return
    if manifest.get("blob_sha256") != digest:
        report["errors"].append("the manifest pins another archive stream")
    decoder = manifest.get("decoder")
    if decoder_path is not None:
        if not pathlib.Path(decoder_path).exists():
            report["errors"].append(f"the manifest names a decoder that is missing: {decoder}")
        else:
            recorded = manifest.get("decoder_sha256")
            actual = sha256_file(decoder_path)
            if recorded != actual:
                report["errors"].append("the manifest pins another decoder")
            report["checked"]["decoder_sha256"] = actual

    starts, documents = decode_archive(blob)
    entries = manifest.get("entries") or []

    # The entry table is the one record of which id lives in which document, and it is
    # pinned by the reviewed inventory. A manifest that only agrees with itself can swap
    # two ids and look perfect (W11 Task3). The pin has to be checked before the table is
    # read for identities, otherwise a coordinated edit answers its own question.
    recorded_entries = None
    if entries_path is not None:
        actual_entries = sha256_file(entries_path)
        report["checked"]["entries_sha256"] = actual_entries
        if not expected_entries_sha256:
            if mode == "full":
                report["errors"].append(
                    "full verification needs the reviewed entry table digest; "
                    "pass --expected-entries-sha256 from the approved build record")
                return
        elif expected_entries_sha256 != actual_entries:
            report["errors"].append(
                "the entry table digest does not match the reviewed inventory: "
                + actual_entries + " is not " + expected_entries_sha256)
            return
        table = load_json(entries_path)
        if not isinstance(table, dict) or not isinstance(table.get("levels"), list):
            report["errors"].append(
                "the entry table is not a level table: expected an object with a levels array")
            return
        recorded_entries = table.get("levels") or []
        fault = row_problem(recorded_entries, ("id", "document", "offset", "slot_length",
                                               "payload_length"), "the entry table",
                            integers=("document", "offset", "slot_length", "payload_length"),
                            texts=("id",))
        if fault:
            report["errors"].append(fault)
            return
        report["checked"]["entrypoints"] = len(recorded_entries)
        by_id = {row.get("id"): row for row in recorded_entries}
        if len(by_id) != len(recorded_entries):
            report["errors"].append("the entry table repeats an id")
        manifest_ids = [row.get("id") for row in entries]
        for name in sorted(set(by_id) - set(manifest_ids)):
            report["errors"].append(f"{name}: the manifest has no row for a shipped entry")
        for name in sorted(set(manifest_ids) - set(by_id)):
            report["errors"].append(f"{name}: the manifest names an id the entries do not")
        if len(set(manifest_ids)) != len(manifest_ids):
            report["errors"].append("the manifest repeats an id")
        for row in entries:
            name = row.get("id", "?")
            shipped = by_id.get(name)
            if shipped is None:
                continue
            for field in ("document", "archive_path", "offset", "slot_length",
                          "slot_sha256", "payload_length", "payload_sha256"):
                if row.get(field) != shipped.get(field):
                    report["errors"].append(
                        f"{name}: records a {field.replace('_', ' ')} the entry table does not")

    # The directory decides what the manifest may claim. Without it a table can describe
    # any document it likes and still look consistent with itself (W10-03, W9-03).
    directory = None
    metadata = None
    if obb_path is not None and not pathlib.Path(obb_path).exists():
        # A named archive that is not there is a broken input, not a directory that
        # happened to be absent: the caller asked for a full pass against this file.
        report["errors"].append(f"the archive is missing: {obb_path}")
    if obb_path is not None and pathlib.Path(obb_path).exists():
        directory, metadata = archive_directory(obb_path)
        report["checked"]["directory"] = len(directory)
        if metadata["decompressed_stream_sha256"] != digest:
            report["errors"].append(
                "the archive stream digest is not the blob this table was built from")
        if metadata["decompressed_stream_bytes"] != len(blob):
            report["errors"].append(
                "the archive stream is " + str(metadata["decompressed_stream_bytes"])
                + " bytes, the blob is " + str(len(blob)))
        if len(directory) != len(documents):
            report["errors"].append(
                "the archive directory has " + str(len(directory)) + " documents, the stream has "
                + str(len(documents)))
    report["checked"]["path_table"] = ("archive directory" if directory is not None else
                                      ("recorded archive_path values" if obb_path is None
                                       else "unavailable: archive directory not found"))

    if directory is not None:
        for entry in entries:
            name = entry.get("id", "?")
            index = entry.get("document")
            if not isinstance(index, int) or not 0 <= index < len(directory):
                report["errors"].append(
                    f"{name}: document {index} is outside the archive directory")
                continue
            source = directory[index]
            if (entry.get("archive_path") or "").casefold() != source["path"].casefold():
                report["errors"].append(
                    f"{name}: names an archive path the directory does not have")
            if entry.get("offset") != source["offset"]:
                report["errors"].append(
                    f"{name}: records an offset the directory does not have")
            if entry.get("slot_length") != source["slot_length"]:
                report["errors"].append(
                    f"{name}: records a slot the directory does not cover")
            if entry.get("payload_length") != source["payload_length"]:
                report["errors"].append(
                    f"{name}: records a payload length the directory does not have")
    report["checked"].update({"documents": len(documents), "entries": len(entries),
                              "slots": 0, "payloads": 0, "droppers": 0})
    states_seen = {}

    for entry in entries:
        name = entry.get("id", "?")
        index = entry.get("document")
        if not isinstance(index, int) or not 0 <= index < len(starts):
            report["errors"].append(f"{name}: document {index} is not in the archive")
            continue
        offset = entry.get("offset")
        length = entry.get("slot_length")
        if offset != starts[index]:
            report["errors"].append(f"{name}: offset {offset} is not where document {index} starts")
            continue
        slot = blob[offset:offset + length]
        if sha256_bytes(slot) != entry.get("slot_sha256"):
            report["errors"].append(f"{name}: the slot digest does not match the archive")
        report["checked"]["slots"] += 1
        used = entry.get("payload_length")
        if not isinstance(used, int) or not 0 < used <= len(slot):
            report["errors"].append(f"{name}: the payload length is outside its slot")
            continue
        if sha256_bytes(slot[:used]) != entry.get("payload_sha256"):
            report["errors"].append(f"{name}: the payload digest does not match the archive")
        elif not payload_is_tight(slot, used):
            report["errors"].append(
                f"{name}: the payload length is not what the decoder consumes")
        report["checked"]["payloads"] += 1

        status = entry.get("status")
        if status not in STATUSES:
            report["errors"].append(f"{name}: unknown state {status!r}")
            continue
        states_seen[status] = states_seen.get(status, 0) + 1
        candidates = entry.get("candidates") or []
        if status == "resolved" and len(candidates) != 1:
            report["errors"].append(f"{name}: a resolved row names {len(candidates)} candidates")
        if status in ("unresolved", "no_dropper_declared") and candidates:
            report["errors"].append(f"{name}: a {status} row still names a candidate")
        for candidate in candidates:
            target = candidate.get("document")
            if not isinstance(target, int) or not 0 <= target < len(documents):
                report["errors"].append(f"{name}: a candidate document is not in the archive")
                continue
            try:
                obj = object_at(documents[target], candidate.get("pointer", ""))
            except ValueError as error:
                report["errors"].append(f"{name}: {error}")
                continue
            if obj.get("objclass") != DROPPER:
                report["errors"].append(f"{name}: the pointer does not name a {DROPPER}")
                continue
            shipped = dropper_values(obj)
            kinds = {recorded: typed((obj.get("objdata") or {}).get(name_))[1]
                     for name_, recorded in FIELDS.items()}
            if shipped != candidate.get("values"):
                report["errors"].append(f"{name}: the recorded cadence differs from the archive")
                continue
            if kinds != candidate.get("kinds"):
                report["errors"].append(f"{name}: the recorded value types differ from the archive")
                continue
            report["checked"]["droppers"] += 1

    if obb_path is not None:
        paths = archive_paths(obb_path, len(documents))
        report["checked"]["path_table"] = "archive directory"
        rebuilt = rebuild(blob, entries, paths)
    else:
        # Rebuilding needs the directory that names every document: without it the
        # namespace table would come from the same rows under test, and a pair of
        # matching tables would look like proof. The CLI always passes the archive.
        rebuilt = {}
        report["checked"]["path_table"] = "unavailable without the archive directory"
        report["checked"]["rebuild"] = "skipped: no archive directory"
    counts = {}
    for row in rebuilt.values():
        counts[row["status"]] = counts.get(row["status"], 0) + 1
    report["checked"]["rebuilt_states"] = counts

    seen = {}
    for entry in entries:
        name = entry.get("id")
        seen[name] = seen.get(name, 0) + 1
    repeated = sorted(str(name) for name, count in seen.items() if count > 1)
    if repeated:
        report["errors"].append(f"the manifest repeats a level: {', '.join(repeated[:5])}")
    if entries_path is not None:
        shipped = {row.get("id") for row in (load_json(entries_path).get("levels") or [])}
        for name in sorted(shipped - set(seen)):
            report["errors"].append(f"the manifest drops level {name!r}")
        for name in sorted(set(seen) - shipped):
            report["errors"].append(f"the manifest names a level the archive does not serve: {name!r}")

    for entry in entries:
        name = entry.get("id")
        actual = rebuilt.get(name)
        if actual is None:
            continue
        if entry.get("document") != actual["document"]:
            report["errors"].append(
                f"{name}: the manifest names document {entry.get('document')}, the walk starts at "
                f"{actual['document']}")
            continue
        if entry.get("status") != actual["status"]:
            report["errors"].append(
                f"{name}: the rebuilt state is {actual['status']}, not {entry.get('status')}")
        if entry.get("activation_sha256") != actual["activation_sha256"]:
            report["errors"].append(
                f"{name}: the activation chain does not match the one the walk reaches")
        recorded = entry.get("candidates") or []
        if len(recorded) != len(actual["candidates"]):
            report["errors"].append(
                f"{name}: the manifest names {len(recorded)} candidates, the walk reaches "
                f"{len(actual['candidates'])}")
            continue
        for left, right in zip(recorded, actual["candidates"]):
            for field in ("document", "object", "pointer"):
                if not same_value(left.get(field), right[field]):
                    report["errors"].append(
                        f"{name}: candidate {field} {left.get(field)!r} is not {right[field]!r}")
            left_values = left.get("values") or {}
            left_kinds = left.get("kinds") or {}
            for field, value in right["values"].items():
                if not same_value(left_values.get(field), value):
                    report["errors"].append(
                        f"{name}: recorded {field} {left_values.get(field)!r} is not {value!r}")
                if not same_value(left_kinds.get(field), right["kinds"][field]):
                    report["errors"].append(
                        f"{name}: recorded {field} type {left_kinds.get(field)!r} is not "
                        f"{right['kinds'][field]!r}")

    if ledger_path is not None:
        ledger = load_json(ledger_path)
        if not isinstance(ledger, dict):
            report["errors"].append("the dropper ledger is not an object")
            return
        rows = ledger.get("levels")
        if not isinstance(rows, list):
            report["errors"].append("the dropper ledger has no levels array")
            return
        fault = row_problem(rows, ("id", "status", "declared", "droppers"),
                            "the dropper ledger", texts=("id",), names=("status",))
        if fault:
            report["errors"].append(fault)
            return
        for row in rows:
            problem = (dropper_problem(row.get("droppers"), f"ledger {row['id']}")
                       or declared_problem(row.get("declared"), f"ledger {row['id']}"))
            if problem:
                report["errors"].append(problem)
                return
        for index, row in enumerate(rows):
            candidates = row.get("candidates")
            if candidates is None:
                continue
            if not isinstance(candidates, list) or not all(
                    isinstance(item, str) and item for item in candidates):
                report["errors"].append(
                    f"the dropper ledger row {index} has candidates that are not ids: "
                    f"{candidates!r}")
                return
        states = {}
        for row in rows:
            states[row.get("status")] = states.get(row.get("status"), 0) + 1
        unknown = sorted(set(states) - set(STATUSES))
        if unknown:
            report["errors"].append(f"the ledger uses unknown states: {', '.join(unknown)}")
        if states != states_seen:
            report["errors"].append(
                "the ledger states do not match the manifest: "
                f"{states} vs {states_seen}")
        by_id = {row.get("id"): row for row in rows}
        if len(by_id) != len(entries):
            report["errors"].append(
                f"the ledger covers {len(by_id)} levels but the manifest covers {len(entries)}")
        for entry in entries:
            name = entry.get("id")
            row = by_id.get(name)
            if row is None:
                report["errors"].append(f"{name}: the ledger does not cover this level")
                continue
            if row.get("status") != entry.get("status"):
                report["errors"].append(f"{name}: the ledger reports another state")
            if row.get("activation_sha256") != entry.get("activation_sha256"):
                report["errors"].append(f"{name}: the ledger records another activation chain")
            walked = rebuilt.get(name)
            if walked is not None and row.get("declared") != walked["edges"]:
                # A matching hash only says both sides hashed the same bytes; this says the
                # walk actually reaches these pointers, aliases and targets (Task 3 step 3).
                report["errors"].append(
                    f"{name}: the ledger's edges are not the ones the walk produces")
            pointers = [candidate.get("pointer") for candidate in row.get("droppers") or []]
            recorded = [candidate.get("pointer") for candidate in entry.get("candidates") or []]
            if pointers != recorded:
                report["errors"].append(f"{name}: the ledger names other candidates")
        for row in rows:
            open_choice = row.get("droppers") or []
            evidence = row.get("status_evidence") or []
            if row.get("status") == "ambiguous" and not open_choice and not evidence:
                report["errors"].append(f"{row.get('id')}: an open choice with no candidate")
            if row.get("status") in ("resolved", "ambiguous") and not row.get("declared"):
                report["errors"].append(f"{row.get('id')}: no activation chain was recorded")
        report["checked"]["ledger_states"] = states

    report["complete"] = mode == "full" and not report["errors"]
    return


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--blob", required=True)
    parser.add_argument("--manifest", required=True)
    parser.add_argument("--ledger")
    parser.add_argument("--decoder")
    parser.add_argument("--entries")
    parser.add_argument("--obb")
    parser.add_argument("--mode", choices=("full", "partial"), default="full")
    parser.add_argument("--expected-entries-sha256", dest="expected_entries_sha256")
    args = parser.parse_args()
    report = verify(args.blob, args.manifest, args.ledger, args.decoder, args.entries, args.obb,
                    mode=args.mode, expected_entries_sha256=args.expected_entries_sha256)
    print(json.dumps(report, indent=1, ensure_ascii=False))
    return 1 if report["errors"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
